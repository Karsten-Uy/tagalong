#include "tempogram.h"
#include "dsp_math.h"
#include "tempogram_acf_priv.h"
#include "tempogram_fourier_priv.h"
#include "tempogram_peak_priv.h"
#include "tempogram_priv.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

// TODO: delete this line once every helper below is called
#pragma GCC diagnostic ignored "-Wunused-function"

// What is inside a tempogram_t. Defined here and not in tempogram.h, so that other
// components can only hold a pointer to one, and the _priv.h files stay private.
struct tempogram {
    // Settings
    float frame_sec;
    int   update_frames;
    int   win_frames; // window length
    tempogram_grid_t grid;

    // Parts
    tempogram_fourier_t fourier;
    tempogram_acf_t     acf;
    tempogram_peak_t    peak;

    // The window
    float    novelty[WINDOW_MAX_FRAMES]; // oldest first
    int      novelty_count;              // frames in it so far
    uint32_t frames;                     // tempogram_process calls so far

    // Work space for one update, one value per bin
    float re[TEMPO_MAX_BINS];
    float im[TEMPO_MAX_BINS];
    float power[TEMPO_MAX_BINS];     // re^2 + im^2
    float acf_score[TEMPO_MAX_BINS];
    float score[TEMPO_MAX_BINS];     // the two combined, 0 to 1
};

// ---- Helpers ----------------------------------------------------------------

/**
  Combine the two tempograms into tempogram->score. Scales each one so that its
  highest value is 1, then takes the average, so that a tempo has to do well in
  both to score 1.

  @param tempogram  The tempogram, with power and acf_score filled in
 */
static void tempogram_combine(tempogram_t *tempogram)
{
    // TODO: in silence the highest value is 0, so do not divide by it
    (void)tempogram;
}

/**
  The beat phase at the centre of the window. The Fourier tempogram gives the phase
  at the oldest frame, so move it forward by half a window at the bin's own tempo.

  @param tempogram  The tempogram, with re and im filled in
  @param bin        The bin at the top of the peak
  @return Phase in cycles, 0 to 1; 0 = on a beat
 */
static float tempogram_centre_phase(const tempogram_t *tempogram, int bin)
{
    // TODO: atan2f(im, re) / TWO_PI is the phase at the oldest frame. The centre is
    // (win_frames - 1) / 2 frames later. Use the bin's tempo, not the refined one,
    // because the phase was measured against the bin's wave. Then dsp_wrap_phase
    (void)tempogram, (void)bin;
    return 0.0f;
}

// ---- Public functions -------------------------------------------------------

tempogram_t *tempogram_create(const tempogram_config_t *config)
{
    // TODO: check the settings, work out win_frames and the grid, check that they fit their
    // arrays, allocate, then init the three parts
    (void)config;
    return NULL;
}

bool tempogram_process(tempogram_t *tempogram, float novelty, tempogram_measurement_t *meas)
{
    // TODO: add the frame to the window. Once it is full: both tempograms, combine, select,
    // refine, fill in meas, then move the window along by update_frames
    (void)tempogram, (void)novelty, (void)meas;
    return false;
}

void tempogram_reset(tempogram_t *tempogram)
{
    // TODO: reset the peak chooser and set the novelty to 0. Leave novelty_count and frames
    // alone, or measurements would stop for 8 s
    (void)tempogram;
}
