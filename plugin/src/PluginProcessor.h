#pragma once
#include "BeatFollower.h"
#include <atomic>
#include <juce_audio_processors/juce_audio_processors.h>

// Passes the audio through unchanged, and follows its tempo
class PluginProcessor final : public juce::AudioProcessor
{
public:
    PluginProcessor();

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout &layouts) const override;
    void processBlock(juce::AudioBuffer<float> &buffer, juce::MidiBuffer &) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor *createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    // One unnamed program, because some DAWs cannot handle 0
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String &) override {}

    // There are no settings to save yet
    void getStateInformation(juce::MemoryBlock &) override {}
    void setStateInformation(const void *, int) override {}

    // Written by the audio thread, read by the window
    std::atomic<BeatFollower::State> state{BeatFollower::State::silent};
    std::atomic<float> bpm{0.0f};
    std::atomic<float> peak{0.0f}; // loudest input since the window last set it to 0

private:
    std::unique_ptr<BeatFollower> follower;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PluginProcessor)
};
