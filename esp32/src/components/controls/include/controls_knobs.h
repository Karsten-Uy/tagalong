#pragma once
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
  What the position of each knob means. turn is always 0 = fully left to 1 = fully right.
*/

#define CONTROLS_NOTE_COUNT   4 // positions of the Note knob
#define CONTROLS_VOLUME_MAX   9 // the click's volume goes from 0 to this
#define CONTROLS_VOLUME_START 5 // at power-on

// The output gain, in decibels. It is 0 at power-on, which changes nothing
#define CONTROLS_OUTPUT_DB_MIN  -20
#define CONTROLS_OUTPUT_DB_MAX  6
#define CONTROLS_OUTPUT_DB_STEP 2 // per press

/**
  A plain knob, such as Depth.

  @param turn  The knob's position
  @return 0 to 1. A little way in from each end already gives exactly 0 or 1
 */
float controls_knob(float turn);

/**
  @param turn  The Mix knob's position
  @return How loud the repeats are in the mix, 0 to KNOB_MIX_MAX
 */
float controls_mix(float turn);

/**
  Equal turns multiply the number of repeats by the same amount, which sounds even.

  @param turn  The Feedback knob's position
  @return How loud each repeat is next to the one before it. 0 = no repeats; fully right gives
          KNOB_REPEATS_MAX of them
 */
float controls_feedback(float turn);

/**
  Which position the Note knob is in. Near a border it stays where it was, so
  that a noisy reading cannot switch back and forth.

  @param turn     The Note knob's position
  @param current  What this returned last time; start with 0
  @return 0 to CONTROLS_NOTE_COUNT - 1, in this order: quarter, dotted eighth, eighth,
          eighth triplet
 */
int controls_note_index(float turn, int current);

// The note of each effect, as positions of the Note knob. Start with all zeros. Read delay and
// tremolo directly; change them only through controls_notes_update
typedef struct {
    int   delay;
    int   tremolo;
    int   position;   // of the knob now
    bool  switch_down; // Delay or Tremolo was down at the last call
    float down_turn;  // where the knob was when it went down
} controls_notes_t;

/**
  The Note knob sets both notes. While Delay or Tremolo is down, it sets only the note of that
  effect. If both are down, it sets both.

  @param notes         The notes
  @param turn          The Note knob's position
  @param delay_down    The Delay switch is down
  @param tremolo_down  The Tremolo switch is down
  @return true while a switch is down and the knob has moved by more than NOTE_TURNED since it
          went down
 */
bool controls_notes_update(controls_notes_t *notes, float turn, bool delay_down,
                           bool tremolo_down);

/**
  @param volume  0 to CONTROLS_VOLUME_MAX
  @return Loudness of the click: CLICK_STEP_DB per step, and 0 is silent
 */
float controls_click_level(int volume);

/**
  One press of the - or + button for the output gain.

  @param db    The gain now, in decibels
  @param step  -1 or 1
  @return The new gain, from CONTROLS_OUTPUT_DB_MIN to CONTROLS_OUTPUT_DB_MAX
 */
int controls_output_step(int db, int step);

/**
  @param db  The output gain, in decibels
  @return What to multiply the sound by: 1 for 0 dB
 */
float controls_output_gain(int db);

#ifdef __cplusplus
}
#endif
