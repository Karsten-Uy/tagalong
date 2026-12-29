#pragma once
#include "esp_err.h"

/*
  Where the audio comes from, for as long as there is no ADC: a recording in flash
  ("make clip"), or a click at a steady tempo if there is none. The ADC's input will
  replace this, and nothing else has to change.
*/

/**
  Look for a recording in flash. Call once, before audio_source_read.

  @return ESP_OK, also if there is no recording, or an error if flash cannot be read
 */
esp_err_t audio_source_init(void);

/**
  Get the next block of audio. A recording starts again when it ends. Not
  thread-safe: use it from one task only.

  @param block        Filled with mono samples, -1 to 1
  @param num_samples  Number of samples
 */
void audio_source_read(float *block, int num_samples);
