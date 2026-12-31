#pragma once

typedef struct {
    float freq_hz;
    float rms; // 1 is full scale
} tone_t;

/**
  Find the strongest steady pitches in a recording.

  @param re              The recording. It is overwritten
  @param im              Working space, as long as re
  @param length          Number of samples; a power of 2
  @param sample_rate_hz  Samples per second
  @param tones           Filled with the pitches, strongest first
  @param max_tones       Most pitches to find
  @return How many were found
 */
int spectrum_find_tones(float *re, float *im, int length, float sample_rate_hz, tone_t *tones,
                        int max_tones);

/**
  Find how often short spikes come.

  @param samples         The recording
  @param length          Number of samples
  @param sample_rate_hz  Samples per second
  @param threshold       A sample further from 0 than this is a spike
  @return Spikes per second
 */
float spectrum_spike_rate(const float *samples, int length, float sample_rate_hz, float threshold);
