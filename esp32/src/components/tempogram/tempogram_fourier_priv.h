#pragma once
#include "tempogram_priv.h"

/**
  Fourier tempogram: how well a cosine wave at each tempo fits the novelty.
  Private to the tempogram component.

  Good at the exact tempo and phase, but also finds multiples of the tempo.
*/
typedef struct {
    int   win_frames; // novelty values in one window; 1378 for 8 s
    int   bins;       // tempos to try; 161 for 60 to 220 bpm
    float window[WINDOW_MAX_FRAMES]; // Hann window: fades the ends of the novelty to 0
    float windowed[WINDOW_MAX_FRAMES]; // work space: the novelty times the window

    // How far each tempo's wave turns in one frame, stored as the cos and sin of that
    // angle. One pair per bin, so that compute can turn the wave without cosf or sinf
    float cos_step[TEMPO_MAX_BINS];
    float sin_step[TEMPO_MAX_BINS];
} tempogram_fourier_t;

/**
  Work out the window and the steps. Slow, so call it during setup.

  @param fourier     The Fourier tempogram
  @param grid        The tempos to try
  @param win_frames  Window length, 1 to WINDOW_MAX_FRAMES
  @param frame_sec   Seconds per frame, above 0
 */
void tempogram_fourier_init(tempogram_fourier_t *fourier, const tempogram_grid_t *grid,
                            int win_frames, float frame_sec);

/**
  Measure one window. For each bin, with m = 0 at the oldest frame and
  angle = 2 * pi * bpm / 60 * frame_sec * m:

    re = sum of  novelty[m] * window[m] * cos(angle)
    im = sum of -novelty[m] * window[m] * sin(angle)

  @param fourier  The Fourier tempogram
  @param novelty  win_frames values, oldest first
  @param re, im   Filled with one value per bin
 */
void tempogram_fourier_compute(tempogram_fourier_t *fourier, const float *novelty,
                               float *re, float *im);
