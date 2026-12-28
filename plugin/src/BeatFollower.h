#pragma once
#include <memory>

/**
  Beat follower: the firmware's novelty, tempogram and tracker, one after another. Takes audio
  of any block size and any usual sample rate, and gives the tempo.

  Not thread-safe. No JUCE in here, so that it can be tested alone.
*/
class BeatFollower
{
public:
    enum class State { silent, listening, locked, stopping };

    // Allocates memory, so do not call it on the audio thread
    explicit BeatFollower(double sampleRate);
    ~BeatFollower();

    // false if this sample rate cannot be used. process then does nothing
    bool isReady() const;

    // Adds audio, -1 to 1. The channels are averaged
    void process(const float *const *channels, int numChannels, int numSamples);

    State state() const;

    // The tempo, or 0 while there is no beat (silent or listening)
    float bpm() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
