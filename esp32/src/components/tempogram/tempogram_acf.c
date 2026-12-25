#include "tempogram_acf_priv.h"
#include <assert.h>
#include <math.h>

/**
  Fill acf->by_lag: for each lag, the average of novelty[i] * novelty[i + lag] over
  every pair in the window.

  @param acf      The ACF tempogram
  @param novelty  win_frames values, oldest first
 */
static void tempogram_acf_compute_by_lag(tempogram_acf_t *acf, const float *novelty)
{
    // For each lag, see how well the novelty matches a copy of itself shifted by that much
    for (int lag = acf->lag_min; lag <= acf->lag_max; lag++) {
        // A longer lag leaves fewer frames that overlap
        int pairs = acf->win_frames - lag;

        // Peaks that land on each other make the sum large
        float sum = 0.0f;
        for (int i = 0; i < pairs; i++) sum += novelty[i] * novelty[i + lag];

        // Take the average, so that long lags are not penalised for having fewer pairs
        acf->by_lag[lag - acf->lag_min] = sum / (float)pairs;
    }
}

/**
  Read acf->by_lag at a tempo that falls between two whole lags, by linear
  interpolation between their values.

  @param acf  The ACF tempogram
  @param bpm  A tempo on the grid
  @return The ACF value at that tempo
 */
static float tempogram_acf_value_at(const tempogram_acf_t *acf, float bpm)
{
    // The whole lags on each side of this tempo's beat length, in frames
    int fast_lag = (int)floorf(60.0f / (bpm * acf->frame_sec));

    // Leave room for the slow lag, which is one longer
    if (fast_lag > acf->lag_max - 1) {
        fast_lag = acf->lag_max - 1;
    }
    int slow_lag = fast_lag + 1;

    // Their tempos
    float fast_bpm = 60.0f / ((float)fast_lag * acf->frame_sec);
    float slow_bpm = 60.0f / ((float)slow_lag * acf->frame_sec);

    // Their values
    float fast_value = acf->by_lag[fast_lag - acf->lag_min];
    float slow_value = acf->by_lag[slow_lag - acf->lag_min];

    // How far bpm is from the slow tempo to the fast one, 0 to 1. Measured in tempo, not in
    // lags, to match the notebook
    float frac = (bpm - slow_bpm) / (fast_bpm - slow_bpm);
    return slow_value + frac * (fast_value - slow_value);
}

// ---- Public functions -------------------------------------------------------

void tempogram_acf_init(tempogram_acf_t *acf, const tempogram_grid_t *grid, int win_frames,
                        float frame_sec)
{
    // Set up struct
    acf->grid       = *grid;
    acf->win_frames = win_frames;
    acf->frame_sec  = frame_sec;

    // Frames per beat at the fastest and slowest tempo, rounded outwards to cover both
    float fastest = tempogram_grid_bpm(grid, grid->bins - 1);
    float slowest = tempogram_grid_bpm(grid, 0);
    acf->lag_min = (int)floorf(60.0f / (fastest * frame_sec));
    acf->lag_max = (int)ceilf(60.0f / (slowest * frame_sec));

    // Each lag needs a place in by_lag, and at least one pair of frames in the window
    assert(acf->lag_min >= 1 && acf->lag_max < win_frames);
    assert(acf->lag_max - acf->lag_min + 1 <= ACF_MAX_LAGS);
}

void tempogram_acf_compute(tempogram_acf_t *acf, const float *novelty, float *score)
{
    tempogram_acf_compute_by_lag(acf, novelty);
    for (int k = 0; k < acf->grid.bins; k++) {
        score[k] = tempogram_acf_value_at(acf, tempogram_grid_bpm(&acf->grid, k));
    }
}
