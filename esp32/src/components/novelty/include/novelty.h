#pragma once
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
  Novelty: how much new sound has just started. Takes audio in, and gives one
  value per frame: high when a note or drum hit starts, near 0 otherwise.

  A "frame" is one novelty value (one STFT hop). Not thread-safe: use a
  novelty_t from one task only.
*/

typedef struct novelty novelty_t;

typedef struct {
    int hop_samples; // new samples per frame; must divide evenly into STFT_WINDOW_SAMPLES
} novelty_config_t;

/**
  Create a novelty detector. Allocates memory, so call it during setup.

  @param config  Settings; only needs to stay valid during this call
  @return The novelty detector, or NULL if the settings are invalid or memory ran out
 */
novelty_t *novelty_create(const novelty_config_t *config);

/**
  Free the novelty detector. Do not use it afterwards.

  @param novelty  The novelty detector, or NULL, which does nothing
 */
void novelty_destroy(novelty_t *novelty);

/**
  Add the next block of audio. A block can be smaller than a hop, so most calls
  may not give a value. The first one comes once a whole window has been filled.

  @param novelty      The novelty detector
  @param samples      Mono audio, -1 to 1
  @param num_samples  Number of samples; hop_samples must be a multiple of it
  @param value        Set to the new novelty value, 0 or above, but only when there is one
  @return true if there is a new value
 */
bool novelty_process(novelty_t *novelty, const float *samples, int num_samples, float *value);

#ifdef __cplusplus
}
#endif
