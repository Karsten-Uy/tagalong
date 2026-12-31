#pragma once
#include <stdbool.h>
#include <stddef.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
  Audio driver settings. Pins are GPIO numbers.
*/
typedef struct {
    int  sample_rate_hz; // samples per second, e.g. 44100
    int  block_samples;  // most samples allowed in one driver_audio_write call
    int  dma_blocks;     // blocks queued for output; fewer = less delay
    bool auto_clear;     // true: play silence when late; false: repeat old audio
    int  write_timeout_ms; // longest wait for room in driver_audio_write; at least 10
    int  pin_bclk;       // bit clock, to DAC BCK
    int  pin_lrck;       // left/right clock, to DAC LCK
    int  pin_dout;       // audio data out, to DAC DIN
} driver_audio_config_t;

/**
  Set up and start the audio output. Call once, before any other function here.

  @param config  Settings; only needs to stay valid during this call
  @return ESP_OK, or an error if the settings are invalid or setup fails
 */
esp_err_t driver_audio_init(const driver_audio_config_t *config);

/**
  Play one block of audio.

  Blocks until there is room for the samples.
  Do not call from an interrupt.

  @param left         Samples from -1 to 1; values outside are clipped
  @param right        The same for the right channel. May be the same array as left
  @param num_samples  Number of samples in each, at most block_samples
  @return ESP_OK, or an error if the block was not fully accepted
 */
esp_err_t driver_audio_write(const float *left, const float *right, size_t num_samples);

#ifdef __cplusplus
}
#endif
