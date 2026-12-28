#pragma once
#include "tempogram_priv.h"

/**
  Chooses the tempo from the scores. Private to the tempogram component.

  The strongest peak is often half or double the real tempo, so this also weighs
  up how likely each tempo is, and sticks to a tempo that has been steady.
*/
typedef struct {
    tempogram_grid_t grid;
    float bias[TEMPO_MAX_BINS]; // how likely each tempo is, 0 to 1

    // Hold
    int last_bin; // the last choice, or -1 for none
    int hold_age; // updates that the tempo has stayed the same
} tempogram_peak_t;

/**
  Work out the bias, with no last choice.

  @param peak  The peak chooser
  @param grid  The tempo grid
 */
void tempogram_peak_init(tempogram_peak_t *peak, const tempogram_grid_t *grid);

/**
  Prefer tempos near another one, and forget the last choice.

  @param peak        The peak chooser
  @param centre_bpm  The most likely tempo, above 0
 */
void tempogram_peak_set_centre(tempogram_peak_t *peak, float centre_bpm);

/**
  Forget the last choice, so that the next one is free.

  @param peak  The peak chooser
 */
void tempogram_peak_reset(tempogram_peak_t *peak);

/**
  Choose a tempo. Call once per update, because it counts updates for the hold.

  @param peak   The peak chooser
  @param score  One value per bin, 0 to 1
  @return The chosen bin
 */
int tempogram_peak_select(tempogram_peak_t *peak, const float *score);

/**
  Find the exact tempo near a chosen bin: climb to the top of its peak in the
  Fourier power, then fit a parabola through the top three bins.

  @param grid   The tempo grid
  @param power  Fourier power (re^2 + im^2), one value per bin
  @param bin    The chosen bin
  @param bpm    Set to the exact tempo
  @return The bin at the top of the peak, or bin itself if there is no peak within
          REFINE_MAX_CLIMB bins
 */
int tempogram_peak_refine(const tempogram_grid_t *grid, const float *power, int bin, float *bpm);
