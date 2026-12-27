#pragma once
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
  MIDI clock: turns the tracker's beat into 24 ticks per beat, plus Start and Stop.

  It only works out what to send and when. Sending it over USB is up to the driver.
  Not thread-safe: call everything from the task that runs the tracker.
*/

#define MIDI_CLOCK_TICKS_PER_BEAT 24 // fixed by the MIDI standard
#define MIDI_CLOCK_MAX_TICKS      4  // most ticks in one frame; normally 0 or 1

typedef struct midi_clock midi_clock_t;

typedef struct {
    float frame_sec; // seconds per frame, the same as the tracker's
} midi_clock_config_t;

// The beat at this frame. The same fields as in tracker_output_t
typedef struct {
    bool  active; // false: there is no beat, so the clock stops
    bool  beat;   // true: a beat fell inside this frame
    float phase;  // cycles since the last beat, 0 to 1; can dip just below 0
    float bpm;
} midi_clock_beat_t;

// What to send for this frame, in this order: stop, start, ticks
typedef struct {
    bool  stop;
    bool  start;
    int   tick_count;                      // 0 to MIDI_CLOCK_MAX_TICKS
    float delay_sec[MIDI_CLOCK_MAX_TICKS]; // how long from now to send each tick, 0 to frame_sec
} midi_clock_output_t;

/**
  Create a MIDI clock, stopped. Allocates memory, so call it during setup.

  @param config  Settings; only needs to stay valid during this call
  @return The clock, or NULL if the settings are invalid or memory ran out
 */
midi_clock_t *midi_clock_create(const midi_clock_config_t *config);

/**
  Free the clock. Do not use it afterwards.

  @param clock  The clock, or NULL, which does nothing
 */
void midi_clock_destroy(midi_clock_t *clock);

/**
  Tell the clock that the phase jumped to a new beat (tracker_update returned true).
  Call before the next midi_clock_tick. The count carries on, so the receiver does
  not go back to the start of its song: the next tick waits until the phase gets
  there, at most one beat. Does nothing while stopped.

  @param clock  The clock
  @param phase  The phase right after the jump
 */
void midi_clock_relock(midi_clock_t *clock, float phase);

/**
  Move on by one frame. Call once per frame, right after tracker_tick.

  Start goes out as soon as there is a beat to follow, and the first tick on the
  next beat, because a receiver takes the first tick after Start as beat 1.

  Every tick goes out one frame after its real time. That delay is the same for all
  of them, so the ticks stay even.

  @param clock  The clock
  @param beat   The beat at this frame
  @param out    Filled with what to send
 */
void midi_clock_tick(midi_clock_t *clock, const midi_clock_beat_t *beat, midi_clock_output_t *out);

#ifdef __cplusplus
}
#endif
