#pragma once
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
  Click: a short beep on each beat, added to the sound.

  A beat is only known a little after it happened, and not always equally late. So each click
  starts a fixed time after its beat, which keeps the clicks even. Not thread-safe: use a click
  from one task only.
*/

typedef struct click click_t;

typedef struct {
    int   sample_rate_hz;
    float delay_sec; // from a beat to its click. At least as long as a beat can be late
} click_config_t;

/**
  Create a click, turned off and silent. Allocates memory, so call it during setup.

  @param config  Settings; only needs to stay valid during this call
  @return The click, or NULL if the settings are invalid or memory ran out
 */
click_t *click_create(const click_config_t *config);

/**
  Free the click. Do not use it afterwards.

  @param click  The click, or NULL, which does nothing
 */
void click_destroy(click_t *click);

/**
  @param click    The click
  @param enabled  false starts no new clicks. One that is already sounding fades out as usual
 */
void click_set_enabled(click_t *click, bool enabled);

/**
  @param click  The click
  @param level  Loudest sample, 0 to 1. Used from the next click on
 */
void click_set_level(click_t *click, float level);

/**
  Plan a click for a beat that just happened: delay_sec after the beat, or right away if that
  time has already passed. Call it once per beat.

  @param click  The click
  @param phase  Cycles since the beat, counted at the first sample of the next click_process
  @param bpm    Tempo; 0 or below is ignored, and plans nothing
 */
void click_beat(click_t *click, float phase, float bpm);

/**
  Add the click to some audio.

  @param click        The click
  @param in           Input samples, -1 to 1
  @param out          Filled with num_samples output samples, limited to -1 to 1. May be the
                      same as in
  @param num_samples  Number of samples
 */
void click_process(click_t *click, const float *in, float *out, int num_samples);

#ifdef __cplusplus
}
#endif
