#include "compiler.h"
#include "dllmain.h"
#include "commng/cmmidioutvst.h"
#include <memory>
#include <mutex>
#include <string>
#include <vector>
#include <optional>
#include <cwchar>
#include <cwctype>
#include <cerrno>
#include <climits>

HWND hWndMain = nullptr;
HINSTANCE hInst = nullptr;
static std::unique_ptr<CComMidiOutVst> s_pVst;
static std::mutex s_mutex;
static std::vector<UINT8> midi_buff;
static UINT8 midi_status = 0;
static unsigned midi_length = 0;
static bool midi_exclusive = false;
static bool midi_overflow = false;

static void ResetMidi()
{
    midi_buff.clear();
    midi_status = 0;
    midi_length = 0;
    midi_exclusive = midi_overflow = false;
}

static bool GetCoordinate(const wchar_t* ini, const wchar_t* key, LONG& coordinate)
{
    wchar_t value[64];
    const auto length = GetPrivateProfileStringW(L"Vermouth", key, L"", value, _countof(value), ini);
    if (!length || length >= _countof(value) - 1) return false;
    wchar_t* end = nullptr;
    errno = 0;
    const long number = std::wcstol(value, &end, 10);
    if (end == value || errno == ERANGE) return false;
    while (std::iswspace(*end)) ++end;
    if (*end != L'\0') return false;
    coordinate = number;
    return true;
}

static bool GetPath(std::wstring& path, bool& editor, std::optional<POINT>& position)
{
    wchar_t module[32768];
    const DWORD length = GetModuleFileNameW(hInst, module, _countof(module));
    if (!length || length >= _countof(module)) return false;
    std::wstring ini(module);
    const auto slash = ini.find_last_of(L"\\/");
    const auto dot = ini.find_last_of(L'.');
    ini.replace(dot != std::wstring::npos && dot > slash ? dot : ini.size(), std::wstring::npos, L".ini");
    wchar_t value[32768], expanded[32768];
    const auto count = GetPrivateProfileStringW(L"VST3", L"Module", L"", value, _countof(value), ini.c_str());
    if (!count || count >= _countof(value) - 1) return false;
    const auto required = ExpandEnvironmentStringsW(value, expanded, _countof(expanded));
    if (!required || required > _countof(expanded)) return false;
    path = expanded;
    // Relative paths are based on the adapter DLL, not hoot's working directory.
    if (path.size() < 2 || (path[1] != L':' && path[0] != L'\\' && path[0] != L'/'))
        path = std::wstring(module, slash + 1) + path;
    POINT point{};
    if (GetCoordinate(ini.c_str(), L"WindposX", point.x)
        && GetCoordinate(ini.c_str(), L"WindposY", point.y))
        position = point;
    editor = GetPrivateProfileIntW(L"VST3", L"Editor", 1, ini.c_str()) != 0;
    return true;
}

DLLAPI int WINAPI vermouth_Open(UINT sample_rate)
{
    std::lock_guard<std::mutex> lock(s_mutex);
    if (s_pVst || sample_rate == 0) return -1;
    try
    {
        std::wstring path;
        bool editor;
        std::optional<POINT> position;
        if (!GetPath(path, editor, position)) return -1;
        auto vst = std::make_unique<CComMidiOutVst>();
        if (!vst->Initialize(path.c_str(), sample_rate, editor, hWndMain, position)) return -1;
        s_pVst = std::move(vst);
        ResetMidi();
        return 0;
    }
    catch (...) { return -1; }
}
DLLAPI int WINAPI vermouth_Close(void)
{
    std::lock_guard<std::mutex> lock(s_mutex);
    if (!s_pVst) return -1;
    s_pVst.reset();
    ResetMidi();
    return 0;
}
DLLAPI int WINAPI vermouth_Write(UINT8 data)
{
    std::lock_guard<std::mutex> lock(s_mutex);
    if (!s_pVst) return -1;
    // Realtime messages must not interrupt running status or SysEx.
    if (data >= 0xf8) return -1;
    try
    {
        if (midi_exclusive && data == 0xf7)
        {
            if (!midi_overflow)
            {
                midi_buff.push_back(data);
                s_pVst->Long(midi_buff.data(), static_cast<UINT>(midi_buff.size()));
            }
            ResetMidi();
            return 0;
        }
        if (data & 0x80)
        {
            ResetMidi();
            if (data == 0xf0)
            {
                midi_exclusive = true;
                midi_buff.push_back(data);
                return 0;
            }
            midi_status = data;
            if (data < 0xf0) midi_length = (data & 0xe0) == 0xc0 ? 2 : 3;
            else if (data == 0xf1 || data == 0xf3) midi_length = 2;
            else if (data == 0xf2) midi_length = 3;
            else { ResetMidi(); return data == 0xf6 ? 0 : -1; }
            midi_buff.push_back(data);
            return 0;
        }
        if (midi_exclusive)
        {
            if (midi_buff.size() >= 65535) midi_overflow = true;
            if (!midi_overflow) midi_buff.push_back(data);
            return midi_overflow ? -1 : 0;
        }
        if (!midi_status) return -1;
        if (midi_buff.empty()) midi_buff.push_back(midi_status);
        midi_buff.push_back(data);
        if (midi_buff.size() == midi_length)
        {
            if (midi_status < 0xf0)
            {
                UINT32 message = midi_buff[0] | (UINT32(midi_buff[1]) << 8);
                if (midi_length == 3) message |= UINT32(midi_buff[2]) << 16;
                s_pVst->Short(message);
                midi_buff.clear();
            }
            else ResetMidi();
        }
        return 0;
    }
    catch (...) { ResetMidi(); return -1; }
}
DLLAPI int WINAPI vermouth_ShortMsg(UINT32 data)
{
    std::lock_guard<std::mutex> lock(s_mutex);
    if (!s_pVst) return -1;
    try { s_pVst->Short(data); return 0; } catch (...) { return -1; }
}
DLLAPI int WINAPI vermouth_LongMsg(const UINT8* sysex, UINT32 len)
{
    std::lock_guard<std::mutex> lock(s_mutex);
    if (!s_pVst || (!sysex && len) || len > INT_MAX) return -1;
    try { s_pVst->Long(sysex, len); return 0; } catch (...) { return -1; }
}
DLLAPI int WINAPI vermouth_Get16(SINT16* pcm, UINT32 size)
{
    std::lock_guard<std::mutex> lock(s_mutex);
    if (!s_pVst || (!pcm && size)) return -1;
    try { s_pVst->Process16(pcm, size); return 0; } catch (...) { return -1; }
}
DLLAPI int WINAPI vermouth_Get32(SINT32* pcm, UINT32 size)
{
    std::lock_guard<std::mutex> lock(s_mutex);
    if (!s_pVst || (!pcm && size)) return -1;
    try { s_pVst->Process32(pcm, size); return 0; } catch (...) { return -1; }
}
DLLAPI int WINAPI vermouth_GetFloat(float* pcm, UINT32 size)
{
    std::lock_guard<std::mutex> lock(s_mutex);
    if (!s_pVst || (!pcm && size)) return -1;
    try { s_pVst->ProcessFloat(pcm, size); return 0; } catch (...) { return -1; }
}
DLLAPI HWND WINAPI vermouth_SetParent(HWND hWnd)
{
    std::lock_guard<std::mutex> lock(s_mutex);
    const HWND previous = hWndMain;
    hWndMain = hWnd;
    return previous;
}
BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID)
{
    if (reason == DLL_PROCESS_ATTACH) hInst = instance;
    return TRUE;
}

