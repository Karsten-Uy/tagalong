#pragma once

#ifdef __cplusplus
extern "C" {
#endif

/**
  Denoise: makes the hiss of the input quieter, in two steps.

  First it cuts the treble above what a guitar needs. Then a noise gate fades the sound out while
  it is quiet, and back in when it is louder. Not thread-safe: use a denoise from one task only.
*/

typedef struct denoise denoise_t;

typedef struct {
    int sample_rate_hz; // more than twice the highest frequency that is kept
} denoise_config_t;

/**
  Create a denoise, with the gate closed. Allocates memory, so call it during setup.

  @param config  Settings; only needs to stay valid during this call
  @return The denoise, or NULL if the settings are invalid or memory ran out
 */
denoise_t *denoise_create(const denoise_config_t *config);

/**
  Free the denoise. Do not use it afterwards.

  @param denoise  The denoise, or NULL, which does nothing
 */
void denoise_destroy(denoise_t *denoise);

/**
  Reduce the hiss in some audio.

  @param denoise      The denoise
  @param in           Input samples, -1 to 1
  @param out          Filled with num_samples output samples. May be the same as in
  @param num_samples  Number of samples
 */
void denoise_process(denoise_t *denoise, const float *in, float *out, int num_samples);

#ifdef __cplusplus
}
#endif
