#pragma once
#include "PluginProcessor.h"

// The window: the tempo, whether it is locked, and the input level
class PluginEditor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit PluginEditor(PluginProcessor &);
    void paint(juce::Graphics &) override;

private:
    void timerCallback() override;

    PluginProcessor    &source;
    BeatFollower::State state = BeatFollower::State::silent;
    float bpm   = 0.0f;
    float level = 0.0f; // 0 to 1; falls back slowly, so that peaks can be seen

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PluginEditor)
};
