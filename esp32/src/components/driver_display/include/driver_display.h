#pragma once
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
  The pedal's 4-digit display, a TM1637 module.

  Not thread-safe: call everything from one task. Wiring: docs/wiring.md, stage 3.
*/

#define DRIVER_DISPLAY_DIGITS         4
#define DRIVER_DISPLAY_BRIGHTNESS_MAX 7

typedef struct {
    int pin_clk;    // GPIO number
    int pin_dio;    // GPIO number
    int brightness; // 0 = dimmest, DRIVER_DISPLAY_BRIGHTNESS_MAX = brightest
} driver_display_config_t;

/**
  Set up the pins and clear the display. Call once, before any other function here.

  @param config  Settings; only needs to stay valid during this call
  @return ESP_OK, ESP_ERR_INVALID_ARG if a setting is wrong, or ESP_ERR_NOT_FOUND if the
          display does not answer
 */
esp_err_t driver_display_init(const driver_display_config_t *config);

/**
  Show a text, moved to the right if it is short. It stays until the next call. Blocks while
  it is sent, and returns at once if the display already shows this text.

  @param text  At most DRIVER_DISPLAY_DIGITS characters. "" clears the display. A character
               that the display cannot show is left blank
  @return ESP_OK, ESP_ERR_INVALID_ARG if the text is too long, or ESP_ERR_NOT_FOUND if the
          display does not answer
 */
esp_err_t driver_display_show(const char *text);

#ifdef __cplusplus
}
#endif
