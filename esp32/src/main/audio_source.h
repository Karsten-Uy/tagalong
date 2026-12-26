#pragma once

/*
  Where the audio comes from: a click at a steady tempo, for as long as there is
  no ADC. Its input will replace this, and nothing else has to change.
*/

/**
  Get the next block of audio. Call from the audio task only.

  @param block        Filled with mono samples, -1 to 1
  @param num_samples  Number of samples
 */
void audio_source_read(float *block, int num_samples);
