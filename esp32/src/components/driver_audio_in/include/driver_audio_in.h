#pragma once
#include <stddef.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
  Settings for audio input through the ESP32's own ADC.
*/
typedef struct {
    int sample_rate_hz;  // samples per second, e.g. 44100
    int read_timeout_ms; // longest wait for input in driver_audio_in_read; at least 10
    int pin;             // GPIO number; must be on ADC1 (GPIO 1 to 10)
} driver_audio_in_config_t;

/**
  Set up and start the input. It takes over all of ADC1, so nothing else can use ADC1.

  @param config  Settings; only needs to stay valid during this call
  @return ESP_OK, or an error if the settings are invalid or setup fails
 */
esp_err_t driver_audio_in_init(const driver_audio_in_config_t *config);

/**
  Stop the input and start it again. The ADC then takes its readings at other moments compared to
  the clocks of other hardware, which can change how much noise it picks up. Takes a few
  milliseconds.

  Do not call while driver_audio_in_read is running.

  @return ESP_OK, or an error if the input is not set up or did not start again
 */
esp_err_t driver_audio_in_restart(void);

/**
  Restart the input until it picks up little hiss, which differs from start to start. Takes from
  half a second to two seconds. Works best while the input is silent and the audio output runs.

  Do not call while driver_audio_in_read is running.

  @return ESP_OK, also if the best start could not be matched, or an error if the input stopped
 */
esp_err_t driver_audio_in_find_quiet_start(void);

/**
  Get one block of mono audio.

  Blocks until the samples are there.
  Do not call from an interrupt.

  @param block        Filled with samples from about -1 to 1, with the resting voltage removed
  @param num_samples  Number of samples
  @return ESP_OK, or an error if the block was not fully read. After an error, block may hold
          anything
 */
esp_err_t driver_audio_in_read(float *block, size_t num_samples);

#ifdef __cplusplus
}
#endif
