#pragma once
#include <stdbool.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
  MIDI over USB: the board shows up on a computer as a MIDI device. It uses the native
  USB port, not the one for flashing and logs.

  Only sends the messages of a MIDI clock. Not thread-safe: call driver_midi_send from
  one task only.
*/

typedef struct {
    const char *device_name; // what the computer shows; must stay valid
    int task_core;           // where the USB task runs
    int task_priority;       // above every task that can keep that core busy
} driver_midi_config_t;

// The values are fixed by the MIDI standard
typedef enum {
    DRIVER_MIDI_TICK  = 0xF8, // 24 per beat
    DRIVER_MIDI_START = 0xFA, // the next tick is beat 1
    DRIVER_MIDI_STOP  = 0xFC,
} driver_midi_message_t;

/**
  Set up the USB port and the timers. Call once, before any other function here. Works
  without a cable too: the computer can be plugged in later.

  @param config  Settings; only needs to stay valid during this call, except device_name
  @return ESP_OK, or an error if the setup fails
 */
esp_err_t driver_midi_init(const driver_midi_config_t *config);

/**
  Send a message a little later. Returns at once.

  @param message    What to send
  @param delay_sec  How long from now, 0 or more. 0 sends it as soon as possible
  @return ESP_OK, also when no computer is connected (the message is then dropped).
          ESP_ERR_INVALID_STATE if too many messages are waiting
 */
esp_err_t driver_midi_send(driver_midi_message_t message, float delay_sec);

/**
  @return true if a computer has recognised the board as a MIDI device
 */
bool driver_midi_is_connected(void);

#ifdef __cplusplus
}
#endif
