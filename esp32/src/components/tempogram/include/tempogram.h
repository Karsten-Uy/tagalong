#pragma once
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
  Tempogram: measures the tempo of the last 5 s of novelty, and where the beat
  was. It only measures; the tracker turns the measurements into a steady beat.

  A "frame" is one novelty value (one STFT hop). Frame 0 is the first
  tempogram_process call. Not thread-safe: use a tempogram_t from one task only.
*/

typedef struct tempogram tempogram_t;

typedef struct {
    float frame_sec;     // seconds per frame: STFT hop / sample rate
    int   update_frames; // frames between measurements
    float tempo_min_bpm; // slowest and fastest tempo it can measure
    float tempo_max_bpm;
} tempogram_config_t;

// What the window measured, at the window's centre
typedef struct {
    uint32_t newest_frame;      // newest frame in the window
    float    centre_age_frames; // frames from the window's centre to newest_frame
    float    centre_phase;      // beat phase at the centre, 0 to 1 cycles; 0 = on a beat
    float    bpm;
} tempogram_measurement_t;

/**
  Create a tempogram. Allocates memory, so call it during setup.

  @param config  Settings; only needs to stay valid during this call
  @return The tempogram, or NULL if the settings are invalid or memory ran out. Stops
          the program if the slowest tempo needs more lags than there is room for
 */
tempogram_t *tempogram_create(const tempogram_config_t *config);

/**
  Free the tempogram. Do not use it afterwards.

  @param tempogram  The tempogram, or NULL, which does nothing
 */
void tempogram_destroy(tempogram_t *tempogram);

/**
  Add one frame. Call once for every novelty value. The first measurement comes
  after 5 s, and then there is one every update_frames.

  Calls that return true do all the work and take much longer than the others.

  @param tempogram  The tempogram
  @param novelty    This frame's novelty value
  @param meas       Set to the new measurement, but only when there is one
  @return true if there is a new measurement
 */
bool tempogram_process(tempogram_t *tempogram, float novelty, tempogram_measurement_t *meas);

/**
  Forget what was played, so that the next section does not inherit the tempo of
  the last one. Call on every update while nobody is playing. There are no
  measurements until the 5 s window is full again, because fewer beats can give a
  wrong tempo.

  @param tempogram  The tempogram
 */
void tempogram_reset(tempogram_t *tempogram);

/**
  Say about how fast the music will be. The same playing can often be counted at two tempos,
  such as 90 and 180 bpm, and this decides which one to prefer. It does not have to be exact:
  about 10% off is fine. Keeps what was played, but the next measurement chooses its tempo again.

  Call it only when the hint changes: it works out a value for every tempo.

  @param tempogram  The tempogram
  @param bpm        The expected tempo, or 0 for no hint, which prefers tempos near 100 bpm
 */
void tempogram_set_hint(tempogram_t *tempogram, float bpm);

#ifdef __cplusplus
}
#endif
