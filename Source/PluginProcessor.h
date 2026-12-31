#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Knobs.h"

class NightrootProcessor final : public juce::AudioProcessor
{
public:
    NightrootProcessor();
    const juce::String getName() const override { return "Nightroot"; }
    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void reset() override { resetFlag = true; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return std::numeric_limits<double>::infinity(); }   // keeps hosts calling a generator
    bool hasEditor() const override { return true; }
    juce::AudioProcessorEditor* createEditor() override;
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // ---- used by the editor, message thread ----
    juce::AudioProcessorValueTreeState apvts;
    nr::Engine engine;
    struct Sound { juce::String name; int style = 0, row = 0; float trimDb = 0; nr::Params base {}; std::array<juce::String, nr::kSlots> home, turns; juce::uint32 seed = 1; };
    Sound sound() const { const juce::ScopedLock l (lock); return snd; }
    void loadPreset (int index);
    int presetIndex() const;
    bool setPattern (int slot, const juce::String& home);             // false if the text is not a valid pattern
    void dice();
    float value (const char* id) const { return apvts.getRawParameterValue (id)->load(); }
    juce::MemoryBlock midiFile (int bars) const;
    std::atomic<double> hostBpm { 0 }; std::atomic<bool> hostPlaying { false };

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout layout();
    nr::Patch build (const Sound&, bool useKnobs) const;
    void publish (bool useKnobs);
    Sound snd; juce::CriticalSection lock;
    gio::Mailbox<nr::Patch> box; std::atomic<float> trim { 1 };
    std::array<std::atomic<float>*, nr::kNumKnobs> raw {}; std::array<std::atomic<float>*, nr::kNumChoices> choice {};
    std::vector<float> spare; std::atomic<bool> resetFlag { false }; psy::InternalTransport internal; bool internalOn = false; int maxBlock = 512; double rate = 48000;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NightrootProcessor)
};
