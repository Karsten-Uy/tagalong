#include "PluginProcessor.h"
#include "PluginEditor.h"

// Given: one stereo input and one stereo output
PluginProcessor::PluginProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true))
{
}

// Called before playing starts, and again if the sample rate changes. No audio is waiting for it,
// so this is where to allocate memory
void PluginProcessor::prepareToPlay(double sampleRate, int)
{
    // TODO 6: make a new BeatFollower for this sample rate, in follower. Then set state and bpm
    // from it, so that the window does not show the old tempo
    juce::ignoreUnused(sampleRate);
}

// The DAW asks which channel layouts work
bool PluginProcessor::isBusesLayoutSupported(const BusesLayout &layouts) const
{
    // TODO 7: accept only mono in and out, or stereo in and out.
    // Look at: layouts.getMainInputChannelSet(), juce::AudioChannelSet::mono()
    juce::ignoreUnused(layouts);
    return true;
}

// Called for every block of audio, on the audio thread. It must always finish in time: no
// allocating, no locks, no files, no drawing
void PluginProcessor::processBlock(juce::AudioBuffer<float> &buffer, juce::MidiBuffer &)
{
    juce::ScopedNoDenormals noDenormals; // given: very tiny numbers would be slow

    // The buffer holds the input, and whatever is in it afterwards is the output. So doing
    // nothing passes the audio through

    // TODO 8: give the audio to follower, if there is one.
    // Look at: buffer.getArrayOfReadPointers(), getTotalNumInputChannels()

    // TODO 9: put the results in state, bpm and peak, for the window to read. peak is the
    // loudest sample since the window last cleared it, so it can only go up here.
    // Look at: buffer.getMagnitude()
    juce::ignoreUnused(buffer);
}

// Given: JUCE calls these to make the window and the plugin
juce::AudioProcessorEditor *PluginProcessor::createEditor() { return new PluginEditor(*this); }

juce::AudioProcessor *JUCE_CALLTYPE createPluginFilter() { return new PluginProcessor(); }
