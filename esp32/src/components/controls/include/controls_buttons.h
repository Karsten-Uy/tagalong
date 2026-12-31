#pragma once
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
  Two kinds of button that care about time. They expect presses without bouncing.

  now_ms is the time in milliseconds, from any clock. It may wrap past its highest value:
  always compare a difference (now_ms - before), never two times directly.
*/

// A switch where a short press does one thing, and keeping it down for
// HOLD_PRESS_MS another
typedef struct {
    bool     down;          // down, and may still become a long press
    uint32_t down_since_ms; // only while down
} controls_hold_t;

// A small - or + button: acts once when pressed, then repeats while it is kept down
typedef struct {
    bool     down;
    uint32_t next_ms; // when to act again; only while down
} controls_repeat_t;

/**
  The switch goes down.

  @param hold    The switch; start with all zeros
  @param now_ms  The time
 */
void controls_hold_press(controls_hold_t *hold, uint32_t now_ms);

/**
  The switch comes up. A short press counts only now, because until now it could still
  have become a long one.

  @param hold  The switch
  @return true if it was a short press
 */
bool controls_hold_release(controls_hold_t *hold);

/**
  This press was for something else: it is not a short one, and will not become a long one.

  @param hold  The switch
 */
void controls_hold_cancel(controls_hold_t *hold);

/**
  Notice a long press, without waiting for the release. Call every time the switches are read.

  @param hold    The switch
  @param now_ms  The time
  @return true once per long press, when it has been down for HOLD_PRESS_MS
 */
bool controls_hold_check(controls_hold_t *hold, uint32_t now_ms);

/**
  The button goes down. This press does not count as a repeat.

  @param repeat  The button; start with all zeros
  @param now_ms  The time
 */
void controls_repeat_press(controls_repeat_t *repeat, uint32_t now_ms);

/**
  The button comes up: no more repeats.

  @param repeat  The button
 */
void controls_repeat_release(controls_repeat_t *repeat);

/**
  Call every time the buttons are read.

  @param repeat  The button
  @param now_ms  The time
  @return true when it is time to act again: after REPEAT_AFTER_MS, then every REPEAT_EVERY_MS
 */
bool controls_repeat_check(controls_repeat_t *repeat, uint32_t now_ms);

#ifdef __cplusplus
}
#endif
