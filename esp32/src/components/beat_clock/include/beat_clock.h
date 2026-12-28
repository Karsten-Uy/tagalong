#pragma once
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
  Beat clock: chooses the beat that the whole pedal uses.

    held                       the held tempo
    not held, tracker active   the tracker's beat ("following")
    neither                    the starting tempo

  While it is not following, it keeps the beat going by itself, from where the beat was.
  Not thread-safe: call everything from the task that runs the tracker.
*/

typedef struct beat_clock beat_clock_t;

typedef struct {
    float frame_sec; // seconds per frame, the same as the tracker's
} beat_clock_config_t;

// The tracker's beat at this frame. The same fields as in tracker_output_t
typedef struct {
    bool  active; // false: there is no beat; ignore the fields below
    bool  beat;   // true: a beat fell inside this frame
    float phase;  // cycles since the last beat, 0 to 1; can dip just below 0
    float bpm;
} beat_clock_tracked_t;

// What the player wants
typedef struct {
    bool     held;
    float    held_bpm;  // above 0 while held
    float    start_bpm; // above 0; used when there is nothing to follow
    uint32_t tap_count; // one higher at each tap that sets the beat; starts at 0
    float    tap_phase; // where in the beat that tap was, 0 to 1. 0 = on the beat
} beat_clock_settings_t;

typedef struct {
    bool  following; // true: this is the tracker's beat; false: the clock's own
    bool  beat;      // true: a beat fell inside this frame. Never together with jumped
    bool  jumped;    // true: the phase moved to a new place, so call midi_clock_relock
    float phase;     // cycles since the last beat, 0 to 1; can dip just below 0
    float bpm;
} beat_clock_output_t;

/**
  Create a beat clock, at phase 0. Allocates memory, so call it during setup.

  @param config  Settings; only needs to stay valid during this call
  @return The clock, or NULL if the settings are invalid or memory ran out
 */
beat_clock_t *beat_clock_create(const beat_clock_config_t *config);

/**
  Free the clock. Do not use it afterwards.

  @param clock  The clock, or NULL, which does nothing
 */
void beat_clock_destroy(beat_clock_t *clock);

/**
  Move on by one frame. Call once per frame, right after tracker_tick.

  @param clock     The clock
  @param tracked   The tracker's beat at this frame
  @param settings  The newest settings
  @param out       Filled with the beat to use at this frame
 */
void beat_clock_tick(beat_clock_t *clock, const beat_clock_tracked_t *tracked,
                     const beat_clock_settings_t *settings, beat_clock_output_t *out);

/**
  Pass on a correction from the tracker. Call after each tracker_update, in the same frame as
  beat_clock_tick. Does nothing while the clock keeps its own beat.

  @param clock    The clock
  @param tracked  The tracker's beat after the correction
  @param jumped   What tracker_update returned
  @param out      The output of beat_clock_tick, corrected here
 */
void beat_clock_correct(beat_clock_t *clock, const beat_clock_tracked_t *tracked, bool jumped,
                        beat_clock_output_t *out);

#ifdef __cplusplus
}
#endif
