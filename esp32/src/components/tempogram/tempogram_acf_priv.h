#pragma once
#include "tempogram_priv.h"

/**
  Autocorrelation (ACF) tempogram: how similar the novelty is to itself one beat
  later, for each tempo. Private to the tempogram component.

  Finds half the tempo as well as the tempo itself, where the Fourier tempogram
  finds double. The right tempo is strong in both.
*/
typedef struct {
    tempogram_grid_t grid;
    int   win_frames;
    float frame_sec;
    int   lag_min; // frames per beat at the fastest tempo, rounded down
    int   lag_max; // and at the slowest, rounded up
    float by_lag[ACF_MAX_LAGS]; // work space: the result for lag_min to lag_max
} tempogram_acf_t;

/**
  Set up the lags that cover the tempo grid.

  @param acf         The ACF tempogram
  @param grid        The tempos to try. The slowest must fit in ACF_MAX_LAGS frames per
                     beat, and in the window
  @param win_frames  Window length, 1 to WINDOW_MAX_FRAMES
  @param frame_sec   Seconds per frame, above 0
 */
void tempogram_acf_init(tempogram_acf_t *acf, const tempogram_grid_t *grid, int win_frames,
                        float frame_sec);

/**
  Measure one window.

  @param acf      The ACF tempogram
  @param novelty  win_frames values, oldest first
  @param score    Filled with one value per bin of the tempo grid
 */
void tempogram_acf_compute(tempogram_acf_t *acf, const float *novelty, float *score);
