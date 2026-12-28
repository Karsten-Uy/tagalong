#include "tempogram.h"
#include "dsp_math.h"
#include "tempogram_acf_priv.h"
#include "tempogram_fourier_priv.h"
#include "tempogram_peak_priv.h"
#include "tempogram_priv.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

// What is inside a tempogram_t. Defined here and not in tempogram.h, so that other
// components can only hold a pointer to one, and the _priv.h files stay private.
struct tempogram {

    // Settings
    float frame_sec;
    int   update_frames;
    int   win_frames; // window length
    tempogram_grid_t grid;

    // Parts
    tempogram_acf_t     acf;
    tempogram_fourier_t fourier;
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
    // The highest value of each
    float power_max = 0.0f;
    float acf_max   = 0.0f;
    for (int i = 0; i < tempogram->grid.bins; i++) {
        if (tempogram->power[i] > power_max) {
            power_max = tempogram->power[i];
        }
        if (tempogram->acf_score[i] > acf_max) {
            acf_max = tempogram->acf_score[i];
        }
    }

    // Scales the highest value to 1. In silence it's 0, so use 0 instead of dividing by it
    float power_scale = power_max > COMBINE_MIN_MAX ? 1.0f / power_max : 0.0f;
    float acf_scale   = acf_max > COMBINE_MIN_MAX ? 1.0f / acf_max : 0.0f;

    for (int i = 0; i < tempogram->grid.bins; i++) {
        tempogram->score[i] = (tempogram->power[i] * power_scale + tempogram->acf_score[i] * acf_scale) / 2.0f;
    }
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
    // theta = arctan2(imag, real) is the beat phase RELATIVE TO THE BIN'S REFERENCE WAVE
    // cos(2*pi*omega_bin*m), which has phase 0 at m = 0 (the oldest frame in the window).
    // Dividing by TWO_PI turns radians into cycles
    float oldest_phase    = atan2f(tempogram->im[bin], tempogram->re[bin]) / TWO_PI;

    // How far the beat moves in one frame: beats per minute -> per second -> per frame.
    // The bin's own tempo, not the refined one, as the phase was measured against its wave
    float beats_per_frame = tempogram_grid_bpm(&tempogram->grid, bin) / 60.0f * tempogram->frame_sec;

    // Frames from the oldest one to the centre. - 1 because the oldest is frame 0, so the
    // newest is win_frames - 1. Can end in .5, between two frames
    float centre_frames   = (float)(tempogram->win_frames - 1) / 2.0f;

    // Move the phase forward to the centre, and drop the whole beats
    return dsp_wrap_phase(oldest_phase + beats_per_frame * centre_frames);
}

// ---- Public functions -------------------------------------------------------

tempogram_t *tempogram_create(const tempogram_config_t *config)
{
    // Check the settings. !(x > 0) also catches NaN
    if (config == NULL || !(config->frame_sec > 0.0f)) return NULL;
    if (!(config->tempo_min_bpm > 0.0f) || !(config->tempo_max_bpm > config->tempo_min_bpm)) return NULL;

    // Sizes checks, which must fit their arrays
    int win_frames = (int)lrintf(WINDOW_SEC / config->frame_sec);
    int bins       = (int)lrintf((config->tempo_max_bpm - config->tempo_min_bpm) / TEMPO_STEP_BPM) + 1;
    if (win_frames < 1 || win_frames > WINDOW_MAX_FRAMES) return NULL;
    if (bins > TEMPO_MAX_BINS) return NULL;
    if (config->update_frames < 1 || config->update_frames > win_frames) return NULL;

    // Allocate tempogram
    tempogram_t *tempogram = calloc(1, sizeof(*tempogram));
    if (tempogram == NULL) return NULL;

    // Prepare the struct
    tempogram->frame_sec     = config->frame_sec;
    tempogram->update_frames = config->update_frames;
    tempogram->win_frames    = win_frames;
    tempogram->grid.min_bpm = config->tempo_min_bpm;
    tempogram->grid.bins    = bins;

    // Initialize the various components
    tempogram_fourier_init(&tempogram->fourier, &tempogram->grid, win_frames, config->frame_sec);
    tempogram_acf_init(&tempogram->acf, &tempogram->grid, win_frames, config->frame_sec);
    tempogram_peak_init(&tempogram->peak, &tempogram->grid);

    return tempogram;
}

void tempogram_destroy(tempogram_t *tempogram)
{
    free(tempogram);
}

bool tempogram_process(tempogram_t *tempogram, float novelty, tempogram_measurement_t *meas)
{
    // Add this frame to the window
    tempogram->novelty[tempogram->novelty_count] = novelty;
    tempogram->novelty_count++;
    tempogram->frames++;

    // Not full yet
    if (tempogram->novelty_count < tempogram->win_frames) return false;

    // Measure every tempo in both ways
    tempogram_fourier_compute(&tempogram->fourier, tempogram->novelty, tempogram->re, tempogram->im);
    tempogram_acf_compute(&tempogram->acf, tempogram->novelty, tempogram->acf_score);
    for (int i = 0; i < tempogram->grid.bins; i++) {
        tempogram->power[i] = tempogram->re[i] * tempogram->re[i] + tempogram->im[i] * tempogram->im[i];
    }

    // Choose a tempo, then find it exactly
    tempogram_combine(tempogram);
    int   bin = tempogram_peak_select(&tempogram->peak, tempogram->score);
    float bpm;
    int   top = tempogram_peak_refine(&tempogram->grid, tempogram->power, bin, &bpm);

    // The measurement
    meas->newest_frame      = tempogram->frames - 1; // the first frame is 0
    meas->centre_age_frames = (float)(tempogram->win_frames - 1) / 2.0f;
    meas->centre_phase      = tempogram_centre_phase(tempogram, top);
    meas->bpm               = bpm;

    // Drop the oldest update_frames values, by moving the rest to the front
    int keep = tempogram->win_frames - tempogram->update_frames;
    memmove(tempogram->novelty, &tempogram->novelty[tempogram->update_frames],
            (size_t)keep * sizeof(tempogram->novelty[0]));
    tempogram->novelty_count = keep;

    return true;
}
void tempogram_reset(tempogram_t *tempogram)
{
    tempogram_peak_reset(&tempogram->peak);

    // Empty the window, so that it has to fill up again before the next measurement. Clearing
    // only the values would measure a few beats, and those can give a wrong tempo
    tempogram->novelty_count = 0;
}

void tempogram_set_hint(tempogram_t *tempogram, float bpm)
{
    tempogram_peak_set_centre(&tempogram->peak, bpm > 0.0f ? bpm : BIAS_CENTRE_BPM);
}
