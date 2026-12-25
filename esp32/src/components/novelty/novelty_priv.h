#pragma once

/*
  The novelty's parameters, tuned in model/tempogram.ipynb. Private to the
  novelty component. Settings that other components share are in novelty_config_t.
*/

// Maths
#define TWO_PI 6.28318531f

// STFT
#define STFT_WINDOW_SAMPLES 1024 // a power of 2, for the FFT
#define STFT_BINS           (STFT_WINDOW_SAMPLES / 2 + 1)

// Log compression
#define LOG_GAMMA           1.0f // higher brings out quiet sounds more

// Local mean
#define MEAN_FRAMES         20   // 116 ms
