#pragma once
#include <stdbool.h>
#include "fx_note.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
  Delay: repeats the sound, with the time between repeats set by the tempo.

  Changes to the settings are smoothed, so none of them can click. Not
  thread-safe: call everything from the audio task only.
*/

typedef struct fx_delay fx_delay_t;

typedef struct {
    int   sample_rate_hz;
    float tempo_min_bpm; // slowest tempo it will be given; sets how much memory it needs
} fx_delay_config_t;

/**
  Create a delay, set to an eighth note at 120 bpm, half mix, half feedback, on.
  Allocates memory, so call it during setup.

  @param config  Settings; only needs to stay valid during this call
  @return The delay, or NULL if the settings are invalid or memory ran out
 */
fx_delay_t *fx_delay_create(const fx_delay_config_t *config);

/**
  Free the delay. Do not use it afterwards.

  @param delay  The delay, or NULL, which does nothing
 */
void fx_delay_destroy(fx_delay_t *delay);

/**
  Forget all past audio, and jump straight to the current settings. Clears a lot
  of memory, which is too slow to do while audio is playing.

  @param delay  The delay
 */
void fx_delay_reset(fx_delay_t *delay);

/**
  @param delay  The delay
  @param bpm    New tempo; 0 or below is ignored, which keeps the last one
 */
void fx_delay_set_bpm(fx_delay_t *delay, float bpm);

/**
  @param delay  The delay
  @param note   Time between repeats; an invalid one is ignored
 */
void fx_delay_set_note(fx_delay_t *delay, fx_note_t note);

/**
  @param delay  The delay
  @param mix    0 = only the input, 1 = only the repeats; limited to that range
 */
void fx_delay_set_mix(fx_delay_t *delay, float mix);

/**
  @param delay     The delay
  @param feedback  How loud each repeat is next to the one before it. Limited to
                   just below 1, because at 1 the repeats would never fade
 */
void fx_delay_set_feedback(fx_delay_t *delay, float feedback);

/**
  @param delay    The delay
  @param enabled  false fades to only the input (bypass). It still records, so
                  the repeats are ready when it is turned back on
 */
void fx_delay_set_enabled(fx_delay_t *delay, bool enabled);

/**
  Run the delay on one block of audio.

  @param delay        The delay
  @param in           Mono audio, -1 to 1
  @param out          Filled with num_samples samples, -1 to 1; can be the same array as in
  @param num_samples  Number of samples, any amount
 */
void fx_delay_process(fx_delay_t *delay, const float *in, float *out, int num_samples);

#ifdef __cplusplus
}
#endif
