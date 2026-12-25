#include "tempogram_peak_priv.h"
#include <math.h>
#include <stdbool.h>

// TODO: delete this line once every helper below is called
#pragma GCC diagnostic ignored "-Wunused-function"

// ---- Helpers ----------------------------------------------------------------

/**
  @return true if the score has a peak at this bin. Never at the first or last bin,
          which only have one neighbour
 */
static bool is_peak(const tempogram_peak_t *peak, const float *score, int bin)
{
    // TODO: above the bin before it, and at least as high as the one after it
    (void)peak, (void)score, (void)bin;
    return false;
}

/**
  First candidate: the highest score, or its half or double tempo, whichever is
  best after the bias.

  @param peak   The peak chooser
  @param score  One value per bin
  @return The best bin within PEAK_SEARCH_BINS of the three tempos
 */
static int find_octave_bin(const tempogram_peak_t *peak, const float *score)
{
    // TODO
    (void)peak, (void)score;
    return 0;
}

/**
  Second candidate: the best after the bias, out of the PEAK_MAX_COUNT strongest
  peaks. Catches mistakes that are not half or double, such as 3:2.

  @param peak   The peak chooser
  @param score  One value per bin
  @return The bin, or -1 if there are no peaks
 */
static int find_strong_bin(const tempogram_peak_t *peak, const float *score)
{
    // TODO: skip peaks below PEAK_KEEP_FRAC of the strongest one
    (void)peak, (void)score;
    return -1;
}

/**
  Refuse a sudden jump away from a steady tempo, as long as that tempo still has a
  peak and the new one is not HOLD_GAIN times better. Updates last_bin and hold_age.

  @param peak   The peak chooser
  @param score  One value per bin
  @param bin    The bin chosen so far
  @return bin, or the bin of the steady tempo's peak
 */
static int apply_hold(tempogram_peak_t *peak, const float *score, int bin)
{
    // TODO
    (void)peak, (void)score;
    return bin;
}

// ---- Functions for tempogram.c ----------------------------------------------

void tempogram_peak_init(tempogram_peak_t *peak, const tempogram_grid_t *grid)
{
    // TODO: keep the grid, reset, and fill in the bias for each bin:
    //   octaves = log2f(bpm / BIAS_CENTRE_BPM) / BIAS_WIDTH_OCTAVES
    //   bias    = expf(-octaves * octaves)
    (void)peak, (void)grid;
}

void tempogram_peak_reset(tempogram_peak_t *peak)
{
    // TODO
    (void)peak;
}

int tempogram_peak_select(tempogram_peak_t *peak, const float *score)
{
    // TODO: take the octave bin, unless the strong bin beats it by PEAK_SWITCH_MARGIN after
    // the bias. Then apply the hold
    (void)peak, (void)score;
    return 0;
}

int tempogram_peak_refine(const tempogram_grid_t *grid, const float *power, int bin, float *bpm)
{
    // TODO
    (void)power;
    *bpm = tempogram_grid_bpm(grid, bin);
    return bin;
}
