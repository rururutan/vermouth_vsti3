#include <type_traits>
#include "cmmidioutvst.h"
#include <juce_audio_processors/juce_audio_processors.h>
#include <thread>
#include <future>
#include <cmath>
#include <limits>

struct CComMidiOutVst::Impl
{
    struct Window : juce::DocumentWindow
    {
        Window() : DocumentWindow("Vermouth VST3", juce::Colours::darkgrey, closeButton | minimiseButton) {}
        void closeButtonPressed() override { setVisible(false); }
    };
    std::thread thread;
    std::unique_ptr<juce::AudioPluginInstance> effect;
    std::unique_ptr<Window> window;
    juce::AudioBuffer<float> audio;
    juce::MidiBuffer events;
    static constexpr int blockSize = 128;
    int index = blockSize;
    int outputs = 0;

    ~Impl()
    {
        if (thread.joinable())
        {
            juce::MessageManager::callAsync([this] {
                window.reset();
                if (effect) effect->releaseResources();
                effect.reset();
                juce::MessageManager::getInstance()->stopDispatchLoop();
            });
            thread.join();
        }
    }

    template<class Sample> void Process(Sample* buffer, UINT count)
    {
        juce::ScopedNoDenormals noDenormals;
        while (count != 0)
        {
            if (index == blockSize)
            {
                audio.clear();
                effect->processBlock(audio, events);
                events.clear();
                index = 0;
            }
            const auto size = std::min<UINT>(count, blockSize - index);
            for (UINT i = 0; i < size; ++i, ++index)
                for (int channel = 0; channel < 2; ++channel)
                {
                    double sample = audio.getSample(std::min(channel, outputs - 1), index);
                    if (!std::isfinite(sample)) sample = 0;
                    if constexpr (!std::is_same_v<Sample, float>) {
                        if constexpr (sizeof(Sample) == 2) sample = std::clamp(sample, -1.0, 1.0);
                        // Get32 intentionally retains the legacy 16-bit amplitude scale.
                        sample = std::clamp(sample * 32767.0 - 0.5,
                            double(std::numeric_limits<Sample>::min()), double(std::numeric_limits<Sample>::max()));
                    }
                    *buffer++ = static_cast<Sample>(sample);
                }
            count -= size;
        }
    }
};

CComMidiOutVst::CComMidiOutVst() : m_pImpl(std::make_unique<Impl>()) {}
CComMidiOutVst::~CComMidiOutVst() = default;

bool CComMidiOutVst::Initialize(LPCWSTR lpPath, UINT nRate, bool bEditor, HWND hParent, std::optional<POINT> position)
{
    std::promise<bool> ready;
    auto result = ready.get_future();
    const juce::String path = juce::File(juce::String(lpPath)).getFullPathName();
    auto* p = m_pImpl.get();
    p->thread = std::thread([p, path, nRate, bEditor, hParent, position, &ready] {
        static const int moduleAnchor = 0;
        HMODULE module = nullptr;
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            reinterpret_cast<LPCWSTR>(&moduleAnchor), &module);
        juce::Process::setCurrentModuleInstanceHandle(module);
        juce::ScopedJuceInitialiser_GUI gui;
        bool success = false;
        try
        {
            juce::VST3PluginFormat format;
            juce::OwnedArray<juce::PluginDescription> types;
            format.findAllTypesForFile(types, path);
            juce::String error;
            for (auto* type : types)
            {
                if (!type->isInstrument) continue;
                p->effect = format.createInstanceFromDescription(*type, nRate, Impl::blockSize, error);
                if (p->effect) break;
            }
            if (p->effect)
            {
                p->effect->disableNonMainBuses();
                if (auto* bus = p->effect->getBus(false, 0)) bus->enable(true);
                p->outputs = p->effect->getMainBusNumOutputChannels();
                if (p->outputs > 0 && p->effect->acceptsMidi())
                {
                    p->effect->setRateAndBufferSizeDetails(nRate, Impl::blockSize);
                    p->effect->prepareToPlay(nRate, Impl::blockSize);
                    p->audio.setSize(std::max(p->effect->getTotalNumInputChannels(), p->effect->getTotalNumOutputChannels()), Impl::blockSize);
                    if (bEditor)
                        if (auto* editor = p->effect->createEditorIfNeeded())
                        {
                            p->window = std::make_unique<Impl::Window>();
                            p->window->setUsingNativeTitleBar(true);
                            p->window->setContentOwned(editor, true);
                            p->window->centreWithSize(editor->getWidth(), editor->getHeight());
                            if (position)
                                SetWindowPos(static_cast<HWND>(p->window->getWindowHandle()), nullptr,
                                    position->x, position->y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
                            p->window->setVisible(true);
                            if (hParent) SetWindowLongPtrW(static_cast<HWND>(p->window->getWindowHandle()), GWLP_HWNDPARENT, reinterpret_cast<LONG_PTR>(hParent));
                        }
                    success = true;
                }
            }
            if (!success) OutputDebugStringW(("Vermouth: cannot open VST3 instrument: " + path + " " + error + "\n").toWideCharPointer());
        }
        catch (...) { OutputDebugStringW(L"Vermouth: VST3 initialization failed\n"); }
        ready.set_value(success);
        juce::MessageManager::getInstance()->runDispatchLoop();
    });
    return result.get();
}

void CComMidiOutVst::Short(uint32_t nMessage)
{
    const uint8_t status = nMessage & 0xff;
    if (status < 0x80 || status >= 0xf0) return;
    const uint8_t bytes[] = {status, uint8_t((nMessage >> 8) & 0x7f), uint8_t((nMessage >> 16) & 0x7f)};
    m_pImpl->events.addEvent(bytes, (status & 0xe0) == 0xc0 ? 2 : 3, m_pImpl->index % Impl::blockSize);
}
void CComMidiOutVst::Long(const uint8_t* lpMessage, UINT cbMessage)
{
    if (lpMessage && cbMessage > 0 && cbMessage <= INT_MAX)
        m_pImpl->events.addEvent(lpMessage, static_cast<int>(cbMessage), m_pImpl->index % Impl::blockSize);
}
void CComMidiOutVst::Process16(int16_t* lpBuffer, UINT nBufferCount) { m_pImpl->Process(lpBuffer, nBufferCount); }
void CComMidiOutVst::Process32(int32_t* lpBuffer, UINT nBufferCount) { m_pImpl->Process(lpBuffer, nBufferCount); }
void CComMidiOutVst::ProcessFloat(float* lpBuffer, UINT nBufferCount) { m_pImpl->Process(lpBuffer, nBufferCount); }




