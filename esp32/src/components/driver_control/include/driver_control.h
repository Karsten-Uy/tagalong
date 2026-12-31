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
    DRIVER_CONTROL_POT_MIX,
    DRIVER_CONTROL_POT_FEEDBACK,
    DRIVER_CONTROL_POT_DEPTH,
    DRIVER_CONTROL_POT_NOTE,
    DRIVER_CONTROL_POT_COUNT,
} driver_control_pot_t;

typedef enum {
    DRIVER_CONTROL_SWITCH_DELAY,
    DRIVER_CONTROL_SWITCH_TREMOLO,
    DRIVER_CONTROL_SWITCH_TAP,
    DRIVER_CONTROL_SWITCH_CLICK,
    DRIVER_CONTROL_SWITCH_COUNT,
} driver_control_switch_t;

// The small buttons, from the lowest voltage to the highest
typedef enum {
    DRIVER_CONTROL_BUTTON_LEVEL,
    DRIVER_CONTROL_BUTTON_VOLUME_DOWN,
    DRIVER_CONTROL_BUTTON_VOLUME_UP,
    DRIVER_CONTROL_BUTTON_BPM_DOWN,
    DRIVER_CONTROL_BUTTON_BPM_UP,
    DRIVER_CONTROL_BUTTON_NONE, // nothing pressed
} driver_control_button_t;

typedef enum {
    DRIVER_CONTROL_LED_DELAY,
    DRIVER_CONTROL_LED_TREMOLO,
    DRIVER_CONTROL_LED_CLICK,
    DRIVER_CONTROL_LED_BEAT,
    DRIVER_CONTROL_LED_HOLD,
    DRIVER_CONTROL_LED_SLOWER,
    DRIVER_CONTROL_LED_FASTER,
    DRIVER_CONTROL_LED_COUNT,
} driver_control_led_t;

// Pins are GPIO numbers. The pots and the small buttons must be on ADC2: GPIO 11 to 20
typedef struct {
    int pin_pot[DRIVER_CONTROL_POT_COUNT];
    int pin_switch[DRIVER_CONTROL_SWITCH_COUNT];
    int pin_buttons; // all five share it
    int pin_led[DRIVER_CONTROL_LED_COUNT];
    int pot_full_mv; // what a pot gives when turned fully left, its highest voltage
} driver_control_config_t;

typedef struct {
    float pot[DRIVER_CONTROL_POT_COUNT];            // 0 = fully left, 1 = fully right
    bool  switch_down[DRIVER_CONTROL_SWITCH_COUNT]; // true for as long as it is held down
    driver_control_button_t button;                 // only one at a time can be read
} driver_control_state_t;

/**
  Set up the pins, with all lights off. Call once, before any other function here.

  @param config  Settings; only needs to stay valid during this call
  @return ESP_OK, or an error if a pin cannot do its job or the setup fails
 */
esp_err_t driver_control_init(const driver_control_config_t *config);

/**
  Read everything. Call every 10 ms: the switches and buttons count these calls to tell a
  press from bouncing.

  @param state  Filled with the newest state
  @return ESP_OK, or an error if the analog input failed; state is then not complete
 */
esp_err_t driver_control_read(driver_control_state_t *state);

/**
  Set how bright a light is. It stays like that until the next call.

  @param led         Which one
  @param brightness  0 = off, 1 = fully on; values outside are limited
 */
void driver_control_set_led(driver_control_led_t led, float brightness);

#ifdef __cplusplus
}
#endif
