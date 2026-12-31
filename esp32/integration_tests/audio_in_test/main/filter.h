#pragma once

#define FILTER_STAGES 2

/** A filter that cuts everything above or below a frequency, by 24 dB per octave. */
typedef struct {
    float b0, b1, b2, a1, a2;
    float z1, z2;
} filter_stage_t;

typedef struct {
    filter_stage_t stages[FILTER_STAGES];
} filter_t;

/**
  Set up a filter that keeps what is below a frequency.

  @param filter          The filter
  @param cutoff_hz       Where it starts to cut, below half of sample_rate_hz
  @param sample_rate_hz  Samples per second
 */
void filter_init_lowpass(filter_t *filter, float cutoff_hz, float sample_rate_hz);

/**
  Set up a filter that keeps what is above a frequency.

  @param filter          The filter
  @param cutoff_hz       Where it starts to cut, below half of sample_rate_hz
  @param sample_rate_hz  Samples per second
 */
void filter_init_highpass(filter_t *filter, float cutoff_hz, float sample_rate_hz);

/**
  Filter one sample.

  @param filter  The filter
  @param sample  The sample
  @return The filtered sample
 */
float filter_process(filter_t *filter, float sample);
