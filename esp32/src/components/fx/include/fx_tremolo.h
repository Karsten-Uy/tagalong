#pragma once
#include <stdbool.h>
#include "fx_note.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
  Tremolo: turns the volume down and up again, once per note, loudest on the beat.

  Unlike the delay it needs to know where the beat is, not only how fast it goes.
  The volume is smoothed, so no setting can click. Not thread-safe: use a
  tremolo from one task only.
*/

typedef struct fx_tremolo fx_tremolo_t;

typedef struct {
    int sample_rate_hz;
} fx_tremolo_config_t;

/**
  Create a tremolo, turned on, with the settings at the TREMOLO_DEFAULT values in
  fx_priv.h. Allocates memory, so call it during setup.

  @param config  Settings; only needs to stay valid during this call
  @return The tremolo, or NULL if the settings are invalid or memory ran out
 */
fx_tremolo_t *fx_tremolo_create(const fx_tremolo_config_t *config);

/**
  Free the tremolo. Do not use it afterwards.

  @param tremolo  The tremolo, or NULL, which does nothing
 */
void fx_tremolo_destroy(fx_tremolo_t *tremolo);

/**
  Start again on a beat, at full volume. Keeps the settings.

  @param tremolo  The tremolo
 */
void fx_tremolo_reset(fx_tremolo_t *tremolo);

/**
  @param tremolo  The tremolo
  @param bpm      New tempo; 0 or below is ignored, which keeps the last one
 */
void fx_tremolo_set_bpm(fx_tremolo_t *tremolo, float bpm);

/**
  Line up with the beat, from the next sample on.

  @param tremolo  The tremolo
  @param phase    Cycles since the last beat: 0 = on a beat, 0.5 = halfway to the
                  next. Any value is fine, also below 0
 */
void fx_tremolo_set_phase(fx_tremolo_t *tremolo, float phase);

/**
  @param tremolo  The tremolo
  @param note     Time between pulses; an invalid one is ignored
 */
void fx_tremolo_set_note(fx_tremolo_t *tremolo, fx_note_t note);

/**
  @param tremolo  The tremolo
  @param depth    0 = no effect, 1 = silent between pulses; limited to that range
 */
void fx_tremolo_set_depth(fx_tremolo_t *tremolo, float depth);

/**
  @param tremolo  The tremolo
  @param enabled  false fades to the unchanged input (bypass). It keeps counting
                  beats, so it is still in time when it is turned back on
 */
void fx_tremolo_set_enabled(fx_tremolo_t *tremolo, bool enabled);

/**
  Run the tremolo on one block of audio.

  @param tremolo      The tremolo
  @param in           Mono audio, -1 to 1
  @param out          Filled with num_samples samples; can be the same array as in
  @param num_samples  Number of samples, any amount
 */
void fx_tremolo_process(fx_tremolo_t *tremolo, const float *in, float *out, int num_samples);

#ifdef __cplusplus
}
#endif
