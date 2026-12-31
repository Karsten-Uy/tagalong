#pragma once
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
  Chooses what the 4-digit display shows. It only makes the text; it does not send it.
*/

#define CONTROLS_DISPLAY_TEXT_SIZE 5 // 4 characters and the ending '\0'

// What the pedal is doing now
typedef struct {
    bool     held;        // the tempo is held at held_bpm
    float    held_bpm;    // only used while held
    float    tracked_bpm; // the tracker's tempo, or 0
    float    start_bpm;   // for when it is not held and there is no beat
    bool     output_mixed;
    bool     sets_output; // Volume - and + set the output gain now
    int      output_db;   // the output gain, in decibels
    bool     tremolo_first; // the order of the effects
    unsigned clip_count;  // higher than last time: the input was too loud since then
} controls_display_input_t;

// Start with all zeros. Change it only through the function below
typedef struct {
    bool     last_mixed;      // output_mixed at the last call
    bool     mode_on;         // the output mode is on the display since mode_ms
    uint32_t mode_ms;
    bool     last_tremolo_first; // the same three for the order of the effects
    bool     order_on;
    uint32_t order_ms;
    unsigned last_clip_count; // clip_count at the last call
    bool     clip_on;         // CLIP is on since clip_ms
    uint32_t clip_ms;
    float    shown_bpm;       // the tracked tempo on the display since bpm_ms; 0 = none
    uint32_t bpm_ms;
} controls_display_t;

/**
  The text for this moment. The first of these that is true:

    the output mode changed         "SPLt" or "both", for DISPLAY_MESSAGE_MS
    the order of the effects changed  "t-d" or "d-t", for DISPLAY_MESSAGE_MS
    Volume sets the output gain     "G -4"
    the input was too loud          "CLIP", for DISPLAY_MESSAGE_MS
    the tempo is held               held_bpm
    there is a tracked tempo        tracked_bpm, changing once per DISPLAY_BPM_MS
    otherwise                       start_bpm, blinking

  @param display  What it remembers from the last call
  @param now_ms   The time
  @param input    What the pedal is doing now
  @param text     Filled with the text. "" while a blink is off
 */
void controls_display_update(controls_display_t *display, uint32_t now_ms,
                             const controls_display_input_t *input,
                             char text[CONTROLS_DISPLAY_TEXT_SIZE]);

#ifdef __cplusplus
}
#endif
