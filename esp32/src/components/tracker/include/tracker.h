#pragma once
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
  Beat tracker: follows the beat of the music and keeps time between measurements.

  A "frame" is one novelty value (one STFT hop). Frame 0 is the first
  tracker_tick call. Not thread-safe: use a tracker from one task only.
*/

typedef struct tracker tracker_t;

typedef struct {
    float frame_sec;     // seconds per frame: STFT hop / sample rate
    int   update_frames; // frames between tempogram measurements
    float tempo_min_bpm;
    float tempo_max_bpm;
    float on_level;      // novelty energy that counts as playing; depends on input gain
} tracker_config_t;

typedef enum {
    TRACKER_SILENT,   // nobody is playing
    TRACKER_WARMUP,   // playing has started, not trusted yet
    TRACKER_PLAYING,  // following the music
    TRACKER_COOLDOWN, // playing may have stopped; the beat carries on
} tracker_fsm_state_t;

// One tempogram result: what its window measured, at the window's centre
typedef struct {
    uint32_t newest_frame;      // newest frame in the window
    float    centre_age_frames; // frames from the window's centre to newest_frame
    float    centre_phase;      // beat phase at the centre, in cycles; 0 = on a beat
    float    bpm;
} tracker_measurement_t;

typedef struct {
    tracker_fsm_state_t state;
    bool  active; // true: there is a beat to follow; false: ignore the fields below
    bool  beat;   // true: a beat fell inside this frame
    float phase;  // cycles since the last beat, 0 to 1; can dip just below 0
    float bpm;
} tracker_output_t;

/**
  Create a tracker. Allocates memory, so call it during setup.

  @param config  Settings; only needs to stay valid during this call
  @return The tracker, or NULL if the settings are invalid or memory ran out
 */
tracker_t *tracker_create(const tracker_config_t *config);

/**
  Free the tracker. Do not use it afterwards.

  @param tracker  The tracker, or NULL, which does nothing
 */
void tracker_destroy(tracker_t *tracker);

/**
  Let go of the beat and find a new one, for when it followed the wrong tempo. It still knows
  whether somebody is playing, so it can lock again as soon as the last few tempos agree. To
  forget what was played as well, also call tempogram_reset.

  @param tracker  The tracker
 */
void tracker_reset(tracker_t *tracker);

/**
  Advance the beat by one frame. Call once for every novelty value.

  @param tracker  The tracker
  @param novelty  This frame's novelty value
  @param out      Filled with the beat at this frame
 */
void tracker_tick(tracker_t *tracker, float novelty, tracker_output_t *out);

/**
  Correct the beat with a new tempogram measurement. Call after the
  tracker_tick of the current frame. The measurement may be a few frames old.

  @param tracker  The tracker
  @param meas     The measurement
  @param out      The output
  @return true if the phase jumped to a new beat instead of being nudged
 */
bool tracker_update(tracker_t *tracker, const tracker_measurement_t *meas, tracker_output_t *out);

#ifdef __cplusplus
}
#endif
