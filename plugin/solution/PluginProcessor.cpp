#include "PluginProcessor.h"
#include "PluginEditor.h"

PluginProcessor::PluginProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true))
{
}

void PluginProcessor::prepareToPlay(double sampleRate, int)
{
    follower = std::make_unique<BeatFollower>(sampleRate);
    jassert(follower->isReady());
    state = follower->state();
    bpm   = follower->bpm();
}

bool PluginProcessor::isBusesLayoutSupported(const BusesLayout &layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == layouts.getMainInputChannelSet() &&
           (out == juce::AudioChannelSet::mono() || out == juce::AudioChannelSet::stereo());
}

void PluginProcessor::processBlock(juce::AudioBuffer<float> &buffer, juce::MidiBuffer &)
{
    juce::ScopedNoDenormals noDenormals;
    if (follower == nullptr) return;

    // The buffer already holds the input, so leaving it alone passes the audio through
    const int samples = buffer.getNumSamples();
    follower->process(buffer.getArrayOfReadPointers(), getTotalNumInputChannels(), samples);

    state = follower->state();
    bpm   = follower->bpm();
    peak  = juce::jmax(peak.load(), buffer.getMagnitude(0, samples));
}

juce::AudioProcessorEditor *PluginProcessor::createEditor() { return new PluginEditor(*this); }

juce::AudioProcessor *JUCE_CALLTYPE createPluginFilter() { return new PluginProcessor(); }
