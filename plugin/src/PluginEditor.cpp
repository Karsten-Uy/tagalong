#include "PluginEditor.h"

PluginEditor::PluginEditor(PluginProcessor &p) : AudioProcessorEditor(&p), source(p)
{
    setSize(320, 220); // given: a window without a size does not show

    // TODO 10: start the timer, at about 30 times per second. Look at: startTimerHz()
}

// Called by the timer, on the message thread, where drawing is allowed
void PluginEditor::timerCallback()
{
    // TODO 11: copy state and bpm from source.

    // TODO 12: read source.peak and set it back to 0, in one step (look at:
    // std::atomic::exchange). Let level jump up to a new peak, but fall back slowly.

    // TODO 13: ask JUCE to call paint again. Never call paint yourself
}

// Draws the whole window. Only draws: it should not change anything
void PluginEditor::paint(juce::Graphics &g)
{
    g.fillAll(juce::Colour(0xff2b2f36));
    g.setColour(juce::Colours::white);

    // TODO 14: draw the tempo in large text, or "---" when bpm is 0, instead of this.
    // Look at: g.setFont(), juce::String(bpm, 1)
    g.drawText("Hello", getLocalBounds(), juce::Justification::centred);

    // TODO 15: write the state below it, in green when locked.

    // TODO 16: draw level as a bar along the bottom, red when it is near 1 (clipping).
    // Look at: g.fillRect(), getLocalBounds().removeFromBottom()
}
