#pragma once
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
  What the pedal tells the player: the input level, whether they drift, and the beat.

  The histories store one value per HISTORY_STEP_MS, whatever the rate of the calls. Call their
  update functions at least that often. For now_ms, see controls_buttons.h.
*/

#define CONTROLS_PEAK_COUNT   20 // values that the input level is held for
#define CONTROLS_SETTLE_COUNT 81 // values that must agree. One at each end, so the time they span
                                 // is one HISTORY_STEP_MS less

// The loudest input peak of the last CONTROLS_PEAK_COUNT values
typedef struct {
    float    peak[CONTROLS_PEAK_COUNT]; // the loudest of each HISTORY_STEP_MS
    int      index;                     // the one being filled now
    uint32_t started_ms;                // when that one began
} controls_peak_hold_t;

// The player's own steady tempo, to compare with while the pedal follows
typedef struct {
    float    bpm;                           // the settled tempo; 0 = none yet
    float    last_bpm;                      // of the last call, to notice a sudden change
    float    recent[CONTROLS_SETTLE_COUNT]; // tempos, one per HISTORY_STEP_MS, in a ring
    int      index;                         // where the next one goes
    int      count;                         // how many there are
    uint32_t stored_ms;                     // when the last one was stored
} controls_settled_t;

// The slower and the faster light
typedef struct {
    int side; // -1 = slower is on, 1 = faster is on, 0 = both off
} controls_drift_lights_t;

/**
  @param hold    The peak hold; start with all zeros
  @param now_ms  The time
  @param peak    Loudest input sample since the last call, 0 to 1, where 1 is clipping
  @return The loudest of the last CONTROLS_PEAK_COUNT values, in percent
 */
int controls_peak_hold_update(controls_peak_hold_t *hold, uint32_t now_ms, float peak);

/**
  Call only while there is a beat. Starts at the first tempo it gets, and moves only once
  the player has been steady at another one for CONTROLS_SETTLE_COUNT values. A sudden
  change is a new song, and starts again. To forget it all, set the struct back to zeros.

  @param settled      The settled tempo; start with all zeros
  @param now_ms       The time
  @param tracked_bpm  The tracker's tempo, above 0
  @return The settled tempo
 */
float controls_settled_update(controls_settled_t *settled, uint32_t now_ms, float tracked_bpm);

/**
  How much faster the playing is than a reference. Half and double time count as the same.

  @param tracked_bpm    The tracker's tempo, above 0
  @param reference_bpm  The held or settled tempo, above 0
  @return 0.04 = 4% faster, -0.04 = 4% slower
 */
float controls_drift(float tracked_bpm, float reference_bpm);

/**
  Picks the light that shows which way the player drifts: slower, faster, or none.

  A light goes on when the drift reaches DRIFT_ON, and off again only below DRIFT_OFF, so it
  does not flicker near one limit. It also goes off when the drift changes to the other side.

  @param lights  The lights; start with all zeros
  @param valid   false when it is unsure how the playing compares: both go off
  @param drift   From controls_drift; ignored when not valid
  @return The new side: -1 = slower, 1 = faster, 0 = both off
 */
int controls_drift_lights_update(controls_drift_lights_t *lights, bool valid, float drift);

/**
  Brightness of the beat light: flashes on each beat, and only with a real tempo.

  @param running  true if the tempo is held or tracked, not only the starting one
  @param sure     true if it is held, or the tracker hears playing. false = the beat may be
                  lost, so the flashes are dimmer
  @param phase    Cycles since the last beat, 0 to 1; can dip just below 0
  @param bpm      The tempo, above 0
  @return Brightness, 0 = dark to 1 = full: 1 on the beat, then fading out over a few
          BEAT_FADE_SEC. At most BEAT_DIM when not sure, and always 0 when not running
 */
float controls_beat_light(bool running, bool sure, float phase, float bpm);

#ifdef __cplusplus
}
#endif
