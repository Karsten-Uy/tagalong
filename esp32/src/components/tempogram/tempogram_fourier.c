#include "tempogram_fourier_priv.h"
#include "dsp_math.h"
#include <assert.h>
#include <math.h>

void tempogram_fourier_init(tempogram_fourier_t *fourier, const tempogram_grid_t *grid,
                            int win_frames, float frame_sec)
{
    // Sanity checks
    assert(win_frames >= 1 && win_frames <= WINDOW_MAX_FRAMES && grid->bins <= TEMPO_MAX_BINS);

    // Set up struct
    fourier->win_frames = win_frames;
    fourier->bins       = grid->bins;
    dsp_hann(fourier->window, win_frames);

    // How far each tempo's wave turns per frame, set up here as a LUT to reduce compute time
    for (int k = 0; k < grid->bins; k++) {
        float beats_per_frame = tempogram_grid_bpm(grid, k) / 60.0f * frame_sec; // 0.0097 at 100 bpm
        float angle = TWO_PI * beats_per_frame; // the same in radians: one beat is a full turn
        fourier->cos_step[k] = cosf(angle);
        fourier->sin_step[k] = sinf(angle);
    }
}

void tempogram_fourier_compute(tempogram_fourier_t *fourier, const float *novelty,
                               float *re, float *im)
{
    (void)fourier, (void)novelty, (void)re, (void)im;

    // Apply Hann window
    for (int m = 0; m < fourier->win_frames; m++) {
        fourier->windowed[m] = novelty[m] * fourier->window[m];
    }

    // For each tempo bin, see how well the novelty fits the corresponding
    // waves
    for (int k = 0; k < fourier->bins; k++) {
        float c = 1.0f; // the wave at frame 0: angle 0
        float s = 0.0f;
        float sum_re = 0.0f;
        float sum_im = 0.0f;

        // Get sum of product of waves at each frame, higher sum means
        // greater correlation
        for (int m = 0; m < fourier->win_frames; m++) {
            // How well the novelty fits the wave at this frame
            sum_re += fourier->windowed[m] * c;
            sum_im -= fourier->windowed[m] * s;

            // Turn the wave by one frame
            float next_c = c * fourier->cos_step[k] - s * fourier->sin_step[k];
            s = s * fourier->cos_step[k] + c * fourier->sin_step[k];
            c = next_c;
        }

        re[k] = sum_re;
        im[k] = sum_im;
    }
}
