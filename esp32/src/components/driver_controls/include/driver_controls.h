#pragma once
#include <stdbool.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
  The pedal's knobs, footswitches, small side buttons and lights.

  It only reads and sets them. What they mean is up to the controls component. Not
  thread-safe: call everything from one task. Wiring: docs/wiring.md, stage 3.
*/

typedef enum {
    DRIVER_CONTROLS_POT_MIX,
    DRIVER_CONTROLS_POT_REPEATS,
    DRIVER_CONTROLS_POT_DEPTH,
    DRIVER_CONTROLS_POT_NOTE,
    DRIVER_CONTROLS_POT_COUNT,
} driver_controls_pot_t;

typedef enum {
    DRIVER_CONTROLS_SWITCH_DELAY,
    DRIVER_CONTROLS_SWITCH_TREMOLO,
    DRIVER_CONTROLS_SWITCH_TAP,
    DRIVER_CONTROLS_SWITCH_CLICK,
    DRIVER_CONTROLS_SWITCH_COUNT,
} driver_controls_switch_t;

// The small buttons, from the lowest voltage to the highest
typedef enum {
    DRIVER_CONTROLS_BUTTON_LEVEL,
    DRIVER_CONTROLS_BUTTON_VOLUME_DOWN,
    DRIVER_CONTROLS_BUTTON_VOLUME_UP,
    DRIVER_CONTROLS_BUTTON_BPM_DOWN,
    DRIVER_CONTROLS_BUTTON_BPM_UP,
    DRIVER_CONTROLS_BUTTON_NONE, // nothing pressed
} driver_controls_button_t;

typedef enum {
    DRIVER_CONTROLS_LED_DELAY,
    DRIVER_CONTROLS_LED_TREMOLO,
    DRIVER_CONTROLS_LED_BEAT,
    DRIVER_CONTROLS_LED_LOCKED,
    DRIVER_CONTROLS_LED_HOLD,
    DRIVER_CONTROLS_LED_SLOWER,
    DRIVER_CONTROLS_LED_FASTER,
    DRIVER_CONTROLS_LED_COUNT,
} driver_controls_led_t;

// Pins are GPIO numbers. The pots and the small buttons must be on ADC1: GPIO 1 to 10
typedef struct {
    int pin_pot[DRIVER_CONTROLS_POT_COUNT];
    int pin_switch[DRIVER_CONTROLS_SWITCH_COUNT];
    int pin_buttons; // all five share it
    int pin_led[DRIVER_CONTROLS_LED_COUNT];
    int pot_full_mv; // what a pot gives when turned fully right
} driver_controls_config_t;

typedef struct {
    float pot[DRIVER_CONTROLS_POT_COUNT];            // 0 = fully left, 1 = fully right
    bool  switch_down[DRIVER_CONTROLS_SWITCH_COUNT]; // true for as long as it is held down
    driver_controls_button_t button;                 // only one at a time can be read
} driver_controls_state_t;

/**
  Set up the pins, with all lights off. Call once, before any other function here.

  @param config  Settings; only needs to stay valid during this call
  @return ESP_OK, or an error if a pin cannot do its job or the setup fails
 */
esp_err_t driver_controls_init(const driver_controls_config_t *config);

/**
  Read everything. Call every 10 ms: the switches and buttons count these calls to tell a
  press from bouncing.

  @param state  Filled with the newest state
  @return ESP_OK, or an error if the analog input failed; state is then not complete
 */
esp_err_t driver_controls_read(driver_controls_state_t *state);

/**
  Set how bright a light is. It stays like that until the next call.

  @param led         Which one
  @param brightness  0 = off, 1 = fully on; values outside are limited
 */
void driver_controls_set_led(driver_controls_led_t led, float brightness);

#ifdef __cplusplus
}
#endif
