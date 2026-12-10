#pragma once
#include <windows.h>
#include <cstdint>
#include <memory>
#include <optional>

class CComMidiOutVst
{
public:
    CComMidiOutVst();
    ~CComMidiOutVst();
    bool Initialize(LPCWSTR lpPath, UINT nRate, bool bEditor, HWND hParent, std::optional<POINT> position);
    void Short(uint32_t nMessage);
    void Long(const uint8_t* lpMessage, UINT cbMessage);
    void Process16(int16_t* lpBuffer, UINT nBufferCount);
    void Process32(int32_t* lpBuffer, UINT nBufferCount);
    void ProcessFloat(float* lpBuffer, UINT nBufferCount);
private:
    struct Impl;
    std::unique_ptr<Impl> m_pImpl;
};

