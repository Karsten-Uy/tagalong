#include "tempogram_peak_priv.h"
#include <math.h>
#include <stdbool.h>

// ---- Static Vars ------------------------------------------------------------

static const float octave_ratios[] = PEAK_OCTAVE_RATIOS;
#define NUM_OCTAVE_RATIOS ((int)(sizeof(octave_ratios) / sizeof(octave_ratios[0])))

// ---- Helpers ----------------------------------------------------------------

/**
  Check whether a bin is the top of a peak: higher than the bin before it, and at
  least as high as the bin after it. If two bins tie for the top, only the first
  one counts.

  @param peak   The peak chooser, for the number of bins
  @param score  One value per bin
  @param bin    The bin to check. Any value is safe
  @return true if it is a peak. Always false for the first and last bins, which only
          have one neighbour, and for bins outside the grid
 */
static bool tempogram_peak_is_peak(const tempogram_peak_t *peak, const float *score, int bin)
{
    // if its below the first or beyond last bin, its false
    if (bin < 1 || bin >= peak->grid.bins - 1) {
        return false;
    }

    return score[bin] > score[bin - 1] && score[bin] >= score[bin + 1];
}

/**
  Applies the bias to the score at a specified bin

  @param peak   The peak chooser, for the number of bins
  @param score  One value per bin
  @param bin    The bin to check. Must be inside the grid.
  @return The score of a bin after the bias
 */
static float tempogram_peak_biased_score(const tempogram_peak_t *peak, const float *score, int bin)
{
    return score[bin] * peak->bias[bin];
}

/**
  Choose between the best bin so far and a new one.

  @param peak      The peak chooser
  @param score     One value per bin
  @param best_bin  The best bin so far, or -1 for none
  @param bin       The new bin. Must be inside the grid
  @return Whichever scores higher after the bias. best_bin if they tie
 */
static int tempogram_peak_better_bin(const tempogram_peak_t *peak, const float *score,
                                     int best_bin, int bin)
{
    if (best_bin < 0) return bin; // nothing to beat yet

    float best_value = tempogram_peak_biased_score(peak, score, best_bin);
    float value      = tempogram_peak_biased_score(peak, score, bin);
    return value > best_value ? bin : best_bin;
}

/**
  First candidate: the highest score, or its half or double tempo, whichever is
  best after the bias.

  @param peak   The peak chooser
  @param score  One value per bin
  @return The best bin within PEAK_SEARCH_BINS of the three tempos
 */
static int tempogram_peak_find_octave_bin(const tempogram_peak_t *peak, const float *score)
{
    // Find the bin with the highest value WITHOUT bias
    int raw_top_bin = 0;
    for (int i = 1; i < peak->grid.bins; i++) {
        if (score[i] > score[raw_top_bin]) {
            raw_top_bin = i;
        }
    }

    float top_bpm    = tempogram_grid_bpm(&peak->grid, raw_top_bin);
    int   best_bin   = -1;

    for (int r = 0; r < NUM_OCTAVE_RATIOS; r++) {

        float cur_bpm = top_bpm * octave_ratios[r];

        // Scores are looked up by bin, not by bpm, so turn this tempo into its nearest
        // bin (the reverse of tempogram_grid_bpm). lrintf rounds like Python's round()
        int cur_bpm_centre  = (int)lrintf((cur_bpm - peak->grid.min_bpm) / TEMPO_STEP_BPM);

        // The half or double can be slower or faster than any tempo in the grid. It
        // has no score then, so go to the next ratio
        if (cur_bpm_centre < 0 || cur_bpm_centre >= peak->grid.bins) {
            continue;
        }

        for (int i = cur_bpm_centre - PEAK_SEARCH_BINS; i <= cur_bpm_centre + PEAK_SEARCH_BINS; i++) {
            
            // skip i if it's outside the grid
            if (i < 0 || i >= peak->grid.bins) continue; 

            // Keep this bin if it scores higher after the bias. One of the ratios is 1, so
            // the top peak itself is always checked and best_bin never stays at -1
            best_bin = tempogram_peak_better_bin(peak, score, best_bin, i);
        }
    }

    return best_bin;
}

/**
  Second candidate: the best after the bias, out of the PEAK_MAX_COUNT strongest
  peaks. Catches mistakes that are not half or double, such as 3:2.

  @param peak   The peak chooser
  @param score  One value per bin
  @return The bin, or -1 if there are no peaks
 */
static int tempogram_peak_find_strong_bin(const tempogram_peak_t *peak, const float *score)
{
    int top_bins[PEAK_MAX_COUNT];
    int count = 0;

    // Get the bin positions for the top PEAK_MAX_COUNT peaks
    for (int i = 0; i < peak->grid.bins; i++) {

        // Ignore if not a peak
        if (!tempogram_peak_is_peak(peak, score, i)) continue;

        // Find its place in top_bins, such that 0 has the highest peak,
        // 1 has the second highest and so on
        int pos = count;
        while (pos > 0 && score[top_bins[pos - 1]] < score[i]) {
            pos--;
        }

        // If weaker than whats currently in top_bins, continue
        if (pos >= PEAK_MAX_COUNT) continue;

        // Make room by moving the weaker ones down. If the list is full, drop the last one
        if (count < PEAK_MAX_COUNT) count++;
        for (int j = count - 1; j > pos; j--) {
            top_bins[j] = top_bins[j - 1];
        }
        top_bins[pos] = i;
    }

    // no peaks at all
    if (count == 0) return -1; 

    // A peak must reach this fraction of the strongest one, top_bins[0]. Without this, a
    // tiny peak near BIAS_CENTRE_BPM could win only because the bias favours it
    float keep_level = PEAK_KEEP_FRAC * score[top_bins[0]];
    int   best_bin   = -1; // none yet

    // Of the peaks that are left, choose the best after the bias. This can be a weaker
    // peak at a more likely tempo, such as 100 bpm over a stronger peak at 150
    for (int i = 0; i < count; i++) {

        // Too weak. This compares scores before the bias, as keep_level is too
        if (score[top_bins[i]] < keep_level) continue;

        best_bin = tempogram_peak_better_bin(peak, score, best_bin, top_bins[i]);
    }
    return best_bin;
}

/**
  Refuse a sudden jump away from a steady tempo, as long as that tempo still has a
  peak and the new one is not HOLD_GAIN times better. Updates last_bin and hold_age.

  @param peak   The peak chooser
  @param score  One value per bin
  @param bin    The bin chosen so far
  @return bin, or the bin of the steady tempo's peak
 */
static int tempogram_peak_apply_hold(tempogram_peak_t *peak, const float *score, int bin)
{
    // Nothing to hold on to so use the new bin
    if (peak->last_bin < 0) {
        peak->last_bin = bin;
        peak->hold_age = 0;
        return bin;
    }

    float last_bpm  = tempogram_grid_bpm(&peak->grid, peak->last_bin);
    float tolerance = HOLD_TOL * last_bpm;

    // Determine whether the tempo changes greater than the threshold considering it the same
    // tempo
    bool  jumped    = fabsf(tempogram_grid_bpm(&peak->grid, bin) - last_bpm) > tolerance;

    // If it jumped and the tempo has already been considered steady
    if (jumped && peak->hold_age >= HOLD_MIN_UPDATES) {

        // Find the last tempo's peak: the strongest one within the tolerance
        int hold_bin = -1;
        for (int i = 0; i < peak->grid.bins; i++) {
            // Only bins close to the last tempo
            if (fabsf(tempogram_grid_bpm(&peak->grid, i) - last_bpm) > tolerance) continue;

            // Only the tops of peaks
            if (!tempogram_peak_is_peak(peak, score, i)) continue;

            // Keep the strongest, before the bias
            if (hold_bin < 0 || score[i] > score[hold_bin]) hold_bin = i;
        }

        // Refuse the jump, unless that peak is gone or the new one is much better
        if (hold_bin >= 0 &&
            tempogram_peak_biased_score(peak, score, bin) <=
                HOLD_GAIN * tempogram_peak_biased_score(peak, score, hold_bin)) {
            bin    = hold_bin;
            jumped = false;
        }
    }

    peak->hold_age = jumped ? 0 : peak->hold_age + 1;
    peak->last_bin = bin;
    return bin;
}

// ---- Functions for tempogram.c ----------------------------------------------

void tempogram_peak_init(tempogram_peak_t *peak, const tempogram_grid_t *grid)
{
    // Prepare data structure
    peak->grid = *grid;
    tempogram_peak_set_centre(peak, BIAS_CENTRE_BPM);
}

void tempogram_peak_set_centre(tempogram_peak_t *peak, float centre_bpm)
{
    // The hold would keep the old tempo, even if it is now much less likely
    tempogram_peak_reset(peak);

    // For each bin, assign a bias based on how many octaves its tempo is from
    // the centre: 1 at the centre, falling towards 0 on both sides. This
    // helps prevent half-time and double-time beats from dominating
    for (int i = 0; i < peak->grid.bins; i++) {
        float bpm      = tempogram_grid_bpm(&peak->grid, i);
        float octaves  = log2f(bpm / centre_bpm);
        float distance = octaves / BIAS_WIDTH_OCTAVES;
        peak->bias[i]  = expf(-distance * distance);
    }
}

void tempogram_peak_reset(tempogram_peak_t *peak)
{
    peak->last_bin = -1;
    peak->hold_age = 0;
}

int tempogram_peak_select(tempogram_peak_t *peak, const float *score)
{
    int octave_bin = tempogram_peak_find_octave_bin(peak, score);
    int strong_bin = tempogram_peak_find_strong_bin(peak, score);
    int bin        = octave_bin;

    // Use the strong bin instead, if there is one and it's better by PEAK_SWITCH_MARGIN
    // after the bias
    if (strong_bin >= 0) {
        float octave_value = tempogram_peak_biased_score(peak, score, octave_bin);
        float strong_value = tempogram_peak_biased_score(peak, score, strong_bin);

        if (strong_value > PEAK_SWITCH_MARGIN * octave_value) {
            bin = strong_bin;
        }
    }

    return tempogram_peak_apply_hold(peak, score, bin);
}

int tempogram_peak_refine(const tempogram_grid_t *grid, const float *power, int bin, float *bpm)
{
    int  top     = bin;
    bool reached = false;

    // Climb to the top of the peak in the Fourier power, by moving to the higher
    // neighbour while there is one. The chosen bin may not be the top, because it was
    // chosen on the score (Fourier and ACF together) after the bias, not on this power
    for (int step = 0; step <= REFINE_MAX_CLIMB; step++) {

        // Bound to ensure values make sense at the edges of the power array
        float left  = top > 0 ? power[top - 1] : -1.0f;
        float right = top < grid->bins - 1 ? power[top + 1] : -1.0f;

        // move top accordingly
        if (right > power[top] && right >= left) {
            top++;
        } else if (left > power[top]) {
            top--;
        } else {
            reached = true;
            break;
        }
    }

    // If no top was reached, undo the climb and return the chosen bin's own tempo. The
    // Fourier power has no peak for this tempo, only the ACF does, so there is nothing
    // to refine and climbing further could end up in a different tempo's peak
    if (!reached) {
        *bpm = tempogram_grid_bpm(grid, bin);
        return bin;
    }

    float delta = 0.0f;

    // Fit a parabola through the top bin and its two neighbours, to find where the top
    // is between bins. The first and last bins only have one neighbour, so skip those
    if (top > 0 && top < grid->bins - 1) {
        float y_minus_1 = power[top-1];
        float y_plus_1  = power[top+1];
        float y         = power[top];

        // Only if both neighbours are lower. If one ties, stay on the bin
        if ( (y_minus_1 < y) && (y_plus_1 < y) ) {

            // Don't divide by 0
            if ( (y_minus_1 - 2.0f*y + y_plus_1) < 0.0f ) {
                delta = 0.5f * (y_minus_1 - y_plus_1) / (y_minus_1 - 2.0f*y + y_plus_1);
            }
        }
    }  

    // The top is never more than half a bin away
    if (delta > REFINE_MAX_DELTA) {
        delta = REFINE_MAX_DELTA;
    }
    if (delta < -REFINE_MAX_DELTA) {
        delta = -REFINE_MAX_DELTA;
    }

    // delta is in bins, so turn it into bpm
    *bpm = tempogram_grid_bpm(grid, top) + delta*TEMPO_STEP_BPM;
    return top;
}
