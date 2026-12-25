#pragma once
#include "novelty_priv.h"

/**
  FFT: splits STFT_WINDOW_SAMPLES samples into the frequencies in them. Private
  to the novelty component.

  Plain C, so that it runs on the board and on a computer. The data layout is the
  one esp-dsp uses, so that a faster version can replace it here.
*/
typedef struct {
    // cos and sin of 2 * pi * k / STFT_WINDOW_SAMPLES, worked out once in init
    float cos_table[STFT_WINDOW_SAMPLES / 2];
    float sin_table[STFT_WINDOW_SAMPLES / 2];
} novelty_fft_t;

/**
  Fill in the tables. Slow, so call it during setup.

  @param fft  The FFT
 */
void novelty_fft_init(novelty_fft_t *fft);

/**
  Run the FFT, in place. Not scaled: a sine of amplitude 1 exactly on a bin gives
  a magnitude of STFT_WINDOW_SAMPLES / 2 there, as in numpy.

  @param fft   The FFT
  @param data  2 * STFT_WINDOW_SAMPLES values: re, im, re, im, ... For audio, put
               the samples in re and 0 in im. Afterwards, bin k is data[2 * k] and
               data[2 * k + 1], at k * sample rate / STFT_WINDOW_SAMPLES Hz. For
               audio, only the first STFT_BINS bins matter; the rest mirror them
 */
void novelty_fft_process(const novelty_fft_t *fft, float *data);
