#include <windows.h>
#include <filesystem>
#include <vector>
#include <stdexcept>
#include <iostream>
#include <cstdint>
#include <string>
#define check(condition) do { if (!(condition)) throw std::runtime_error("check failed at line " + std::to_string(__LINE__)); } while (false)
static HWND FindEditor()
{
    HWND found = nullptr;
    EnumWindows([](HWND window, LPARAM context) -> BOOL {
        DWORD process = 0;
        GetWindowThreadProcessId(window, &process);
        wchar_t title[64]{};
        GetWindowTextW(window, title, 64);
        if (process == GetCurrentProcessId() && std::wstring(title) == L"Vermouth VST3")
        {
            *reinterpret_cast<HWND*>(context) = window;
            return FALSE;
        }
        return TRUE;
    }, reinterpret_cast<LPARAM>(&found));
    return found;
}
static int (WINAPI* closeOnFailure)() = nullptr;
int wmain(int argc, wchar_t** argv)
{
    try
    {
        check(argc == 3);
        auto folder = std::filesystem::temp_directory_path() / (L"vermouth-test-" + std::to_wstring(GetCurrentProcessId()));
        std::filesystem::create_directories(folder);
        auto dll = folder / L"vermouth.dll";
        std::filesystem::copy_file(argv[1], dll);
        auto ini = folder / L"vermouth.ini";
        HMODULE module = LoadLibraryW(dll.c_str());
        check(module != nullptr);
        auto open = reinterpret_cast<int (WINAPI*)(UINT)>(GetProcAddress(module, "vermouth_Open"));
        auto close = reinterpret_cast<int (WINAPI*)()>(GetProcAddress(module, "vermouth_Close"));
        closeOnFailure = close;
        auto write = reinterpret_cast<int (WINAPI*)(uint8_t)>(GetProcAddress(module, "vermouth_Write"));
        auto shortMsg = reinterpret_cast<int (WINAPI*)(uint32_t)>(GetProcAddress(module, "vermouth_ShortMsg"));
        auto longMsg = reinterpret_cast<int (WINAPI*)(const uint8_t*, uint32_t)>(GetProcAddress(module, "vermouth_LongMsg"));
        auto get16 = reinterpret_cast<int (WINAPI*)(int16_t*, uint32_t)>(GetProcAddress(module, "vermouth_Get16"));
        auto get32 = reinterpret_cast<int (WINAPI*)(int32_t*, uint32_t)>(GetProcAddress(module, "vermouth_Get32"));
        check(open && close && write && shortMsg && longMsg && get16 && get32 && GetProcAddress(module, "vermouth_SetParent"));
        check(close() == -1 && open(44100) == -1);
        WritePrivateProfileStringW(L"VST3", L"Module", L"missing.vst3", ini.c_str());
        check(open(44100) == -1);
        WritePrivateProfileStringW(L"VST3", L"Module", argv[2], ini.c_str());
        WritePrivateProfileStringW(L"VST3", L"Editor", L"0", ini.c_str());
        check(open(0) == -1);
        for (int cycle = 0; cycle < 5; ++cycle)
        {
            WritePrivateProfileStringW(L"VST3", L"Editor", cycle >= 1 ? L"1" : L"0", ini.c_str());
            const int x = cycle == 2 ? 921 : cycle == 3 ? 0 : -120;
            if (cycle >= 2)
            {
                WritePrivateProfileStringW(L"Vermouth", L"WindposX", std::to_wstring(x).c_str(), ini.c_str());
                WritePrivateProfileStringW(L"Vermouth", L"WindposY", L"650", ini.c_str());
            }
            check(open(cycle == 1 ? 48000 : 44100) == 0);
            check(open(44100) == -1);
            if (cycle >= 1)
            {
                const HWND editor = FindEditor();
                check(editor != nullptr);
                if (cycle >= 2)
                {
                    RECT bounds{};
                    check(GetWindowRect(editor, &bounds));
                    check(bounds.left == x && bounds.top == 650);
                }
            }
            check(get16(nullptr, 1) == -1 && longMsg(nullptr, 1) == -1);
            check(get16(nullptr, 0) == 0);
            check(shortMsg(0x00643c90) == 0);
            std::vector<int16_t> pcm(514);
            check(get16(pcm.data(), 257) == 0);
            check(pcm[0] > 16000 && pcm[1] < -16000 && pcm[512] > 16000);
            // Two-byte running status, interrupted by a realtime byte.
            check(write(0xc0) == 0 && write(1) == 0 && write(0xf8) == -1 && write(2) == 0);
            std::vector<int32_t> wide(1024);
            check(get32(wide.data(), 512) == 0);
            check(wide[1022] > 8000 && wide[1022] < 8300 && wide[1023] < -8000);
            const uint8_t sysex[] = {0xf0, 0x7d, 1, 0xf7};
            check(longMsg(sysex, sizeof(sysex)) == 0);
            check(get16(pcm.data(), 257) == 0 && pcm[512] == 0 && pcm[513] == 0);
            check(close() == 0 && close() == -1);
        }
        closeOnFailure = nullptr;
        FreeLibrary(module);
        std::filesystem::remove_all(folder);
        std::cout << "ABI, initialization failure/reopen, stereo, split blocks, Get32 scale, MIDI running status and SysEx passed\n";
        return 0;
    }
    catch (const std::exception& error) { if (closeOnFailure) closeOnFailure(); std::cerr << error.what() << '\n'; return 1; }
}





