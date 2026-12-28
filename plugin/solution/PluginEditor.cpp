#include "PluginEditor.h"

static constexpr int   REFRESH_HZ = 30;
static constexpr float LEVEL_FALL = 0.9f; // per refresh

static const char *describe(BeatFollower::State state)
{
    switch (state) {
    case BeatFollower::State::silent:    return "No playing";
    case BeatFollower::State::listening: return "Listening";
    case BeatFollower::State::locked:    return "Locked";
    case BeatFollower::State::stopping:  return "Stopping";
    }
    return "";
}

PluginEditor::PluginEditor(PluginProcessor &p) : AudioProcessorEditor(&p), source(p)
{
    setSize(320, 220);
    startTimerHz(REFRESH_HZ);
}

void PluginEditor::timerCallback()
{
    state = source.state;
    bpm   = source.bpm;
    level = juce::jmin(1.0f, juce::jmax(source.peak.exchange(0.0f), level * LEVEL_FALL));
    repaint();
}

void PluginEditor::paint(juce::Graphics &g)
{
    const juce::Colour text(0xffd8dbe0), green(0xff35e06a), blue(0xff3aa0ff), red(0xffff4a3d);
    g.fillAll(juce::Colour(0xff2b2f36));
    auto area = getLocalBounds().reduced(20);

    // Input level, along the bottom
    const auto bar = area.removeFromBottom(8);
    g.setColour(juce::Colour(0xff14161a));
    g.fillRect(bar);
    g.setColour(level > 0.98f ? red : blue);
    g.fillRect(bar.withWidth(juce::roundToInt((float)bar.getWidth() * level)));
    g.setColour(text);
    g.setFont(13.0f);
    g.drawText("Input", area.removeFromBottom(20), juce::Justification::centredLeft);

    g.setColour(state == BeatFollower::State::locked ? green : text);
    g.setFont(18.0f);
    g.drawText(describe(state), area.removeFromBottom(30), juce::Justification::centred);
    g.setFont(72.0f);
    g.drawText(bpm > 0.0f ? juce::String(bpm, 1) : juce::String("---"), area,
               juce::Justification::centred);
}
