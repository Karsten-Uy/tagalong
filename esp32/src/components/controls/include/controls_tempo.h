#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "controls_buttons.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
  The tempo the player asks for, with the Tap / Hold switch and the BPM buttons.

    keep the switch down        hold the tempo; again: follow the playing
    tap 2 or more times         set the tempo and hold it
    BPM buttons                 move the tempo to the next whole number

  In every function, tracked_bpm is the tracker's tempo, or 0 when it has no beat. For
  now_ms, see controls_buttons.h.
*/

#define CONTROLS_TAP_MAX 5 // taps to average over

// Read the first four directly; change them only through the functions below
typedef struct {
    bool  held;      // true: the effects keep held_bpm. false: they follow the playing
    float held_bpm;  // only while held
    float start_bpm; // for when it is not held and there is no beat
    float hint_bpm;  // the last tempo the player set; 0 = none yet

    controls_hold_t hold;                      // the switch, to notice a long press
    uint32_t        tap_ms[CONTROLS_TAP_MAX];  // when the last taps came, oldest first
    int             tap_count;                 // how many of them there are
} controls_tempo_t;

/**
  Start as at power-on: not held, starting at BPM_START, no hint.

  @param tempo  The tempo
 */
void controls_tempo_init(controls_tempo_t *tempo);

/**
  The Tap / Hold switch goes down.

  @param tempo        The tempo
  @param now_ms       The time
  @param tracked_bpm  The tracker's tempo, or 0
  @return true if this tap set the tempo. The beat is then at this tap too
 */
bool controls_tempo_tap(controls_tempo_t *tempo, uint32_t now_ms, float tracked_bpm);

/**
  The Tap / Hold switch comes up.

  @param tempo  The tempo
 */
void controls_tempo_release(controls_tempo_t *tempo);

/**
  Notice a press of HOLD_PRESS_MS, and switch between holding and following. Call every time the
  switches are read.

  @param tempo        The tempo
  @param now_ms       The time
  @param tracked_bpm  The tracker's tempo, or 0
 */
void controls_tempo_check_hold(controls_tempo_t *tempo, uint32_t now_ms, float tracked_bpm);

/**
  A BPM button: move to the next whole number. Holds that tempo if there is a beat, or the
  tracker would replace it at once. Without a beat it only moves start_bpm.

  @param tempo        The tempo
  @param step         -1 or 1
  @param tracked_bpm  The tracker's tempo, or 0
 */
void controls_tempo_nudge(controls_tempo_t *tempo, int step, float tracked_bpm);

/**
  Let go of the tempo, to find it again. Keeps the hint, and starts from it if there is one.

  @param tempo  The tempo
 */
void controls_tempo_listen_again(controls_tempo_t *tempo);

/**
  Remember the tempo, to carry on from if the beat is lost. Call every time the switches
  are read.

  @param tempo        The tempo
  @param tracked_bpm  The tracker's tempo, or 0
 */
void controls_tempo_update(controls_tempo_t *tempo, float tracked_bpm);

#ifdef __cplusplus
}
#endif
