#pragma once

/**
  Start again, with the gate open.

  @param sample_rate_hz  Samples per second
  @param open_level      The level that opens the gate, where 1 is full scale. It is compared with
                         noise_gate_level
 */
void noise_gate_reset(float sample_rate_hz, float open_level);

/**
  Fade the sound out while it is quiet, and back in when it is louder.

  @param block        Samples, changed in place
  @param num_samples  Number of samples
 */
void noise_gate_process(float *block, int num_samples);

/**
  How loud the sound is now, before the gate. High frequencies are left out, so it is lower than
  the peak level of the same sound.

  @return The level, where 1 is full scale
 */
float noise_gate_level(void);
