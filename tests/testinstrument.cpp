#include <juce_audio_processors/juce_audio_processors.h>
class TestInstrument : public juce::AudioProcessor
{
public:
    TestInstrument() : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)) {}
    const juce::String getName() const override { return "VermouthTest"; }
    void prepareToPlay(double, int) override {}
    void releaseResources() override {}
    void processBlock(juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi) override
    {
        for (const auto event : midi)
        {
            auto message = event.getMessage();
            if (message.isNoteOn()) active = true;
            if (message.isNoteOff()) active = false;
            if (message.isProgramChange()) level = message.getProgramChangeNumber() == 2 ? 0.25f : 0.5f;
            if (message.isSysEx()) active = false;
        }
        for (int i = 0; i < audio.getNumSamples(); ++i)
        {
            audio.setSample(0, i, active ? level : 0.0f);
            audio.setSample(1, i, active ? -level : 0.0f);
        }
    }
    bool hasEditor() const override { return true; }
    juce::AudioProcessorEditor* createEditor() override { return new juce::GenericAudioProcessorEditor(*this); }
    double getTailLengthSeconds() const override { return 0; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    int getNumPrograms() override { return 3; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int program) override { level = program == 2 ? 0.25f : 0.5f; }
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock&) override {}
    void setStateInformation(const void*, int) override {}
private:
    bool active = false;
    float level = 0.5f;
};
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new TestInstrument; }

