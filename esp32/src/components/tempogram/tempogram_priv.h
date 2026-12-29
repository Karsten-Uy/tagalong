#pragma once

/*
  The tempogram's parameters, tuned in model/tempogram.ipynb, and the tempo grid
  that its parts share. Private to the tempogram component. Settings that other
  components share are in tempogram_config_t.
*/

// Window
#define WINDOW_SEC         5.0f
#define WINDOW_MAX_FRAMES  1536   // room for WINDOW_SEC

// Tempo grid
#define TEMPO_STEP_BPM     1.0f
#define TEMPO_MAX_BINS     256    // room for the tempo range, in steps of TEMPO_STEP_BPM

// Autocorrelation
#define ACF_MAX_LAGS       256    // room for one beat at the slowest tempo, in frames

// Bias: tempos near the centre are more likely
#define BIAS_CENTRE_BPM    100.0f // until tempogram_set_hint
#define BIAS_WIDTH_OCTAVES 0.5f

// Choosing a peak
#define PEAK_KEEP_FRAC     0.5f   // ignore peaks below this fraction of the strongest
#define PEAK_MAX_COUNT     4      // strongest peaks to choose from
#define PEAK_SEARCH_BINS   2      // to each side of the top peak, its half and its double
#define PEAK_SWITCH_MARGIN 1.0f   // another peak must beat the octave one by this factor
#define PEAK_OCTAVE_RATIOS {1.0f, 1.0f / 2.0f, 2.0f}   // the top peak, its half and its
                                                       // double, must have 1.0f

// Hold: once the tempo is steady, a jump away from it needs a much stronger peak
#define HOLD_GAIN          16.0f
#define HOLD_TOL           0.03f  // what counts as the same tempo, as a fraction of it
#define HOLD_MIN_UPDATES   8      // updates at the same tempo before it is steady

// Refining the peak
#define REFINE_MAX_CLIMB   3      // bins
#define REFINE_MAX_DELTA   0.5f   // bins. Any further, and the next bin would be the top

#define COMBINE_MIN_MAX    1e-12f // a highest value below this counts as silence

// The tempos that are tried: bin 0 is min_bpm, and each bin is TEMPO_STEP_BPM faster
typedef struct {
    float min_bpm;
    int   bins;
} tempogram_grid_t;

/**
  @return The tempo of a bin, in bpm
 */
static inline float tempogram_grid_bpm(const tempogram_grid_t *grid, int bin)
{
    return grid->min_bpm + (float)bin * TEMPO_STEP_BPM;
}
