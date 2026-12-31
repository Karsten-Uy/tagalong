#pragma once
#include "esp_err.h"

/*
  Where the audio comes from: the guitar if AUDIO_LIVE_INPUT is 1. Otherwise a recording in
  flash ("make clip"), or a click at a steady tempo if there is none.
*/

/**
  Set up the guitar input, or look for a recording in flash. Call once, before audio_source_read.
  The guitar input takes up to two seconds, because it looks for a start with little hiss.

  @return ESP_OK, also if there is no recording, or an error if the setup fails
 */
esp_err_t audio_source_init(void);

/**
  Get the next block of audio. A recording starts again when it ends. Not
  thread-safe: use it from one task only.

  @param block        Filled with mono samples, -1 to 1. Silence if the input fails
  @param num_samples  Number of samples
  @return ESP_OK, or an error if the input failed
 */
esp_err_t audio_source_read(float *block, int num_samples);
