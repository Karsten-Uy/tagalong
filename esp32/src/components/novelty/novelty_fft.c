#include "novelty_fft_priv.h"
#include "dsp_math.h"
#include <math.h>

_Static_assert((STFT_WINDOW_SAMPLES & (STFT_WINDOW_SAMPLES - 1)) == 0,
               "the FFT needs a power of 2");

/**
  Put the samples in bit-reversed order, in place: the one at 0000000001 swaps
  with the one at 1000000000, and so on. Done first, so that the passes in
  novelty_fft_process leave the bins in normal order.

  @param data  2 * STFT_WINDOW_SAMPLES values: re, im, re, im, ... Each re and im
               pair moves together
 */
static void reorder(float *data)
{
    int j = 0; // i with its bits reversed
    for (int i = 0; i < STFT_WINDOW_SAMPLES; i++) {
        if (i < j) { // so that each pair is swapped only once
            float re = data[2 * i];
            float im = data[2 * i + 1];
            data[2 * i] = data[2 * j];
            data[2 * i + 1] = data[2 * j + 1];
            data[2 * j] = re;
            data[2 * j + 1] = im;
        }

        // Add 1 to j, but starting from its top bit and carrying downwards
        int bit = STFT_WINDOW_SAMPLES / 2;
        while (bit > 0 && (j & bit) != 0) {
            j -= bit;
            bit /= 2;
        }
        j += bit;
    }
}

void novelty_fft_init(novelty_fft_t *fft)
{
    for (int k = 0; k < STFT_WINDOW_SAMPLES / 2; k++) {
        float angle = TWO_PI * (float)k / STFT_WINDOW_SAMPLES;
        fft->cos_table[k] = cosf(angle);
        fft->sin_table[k] = sinf(angle);
    }
}

void novelty_fft_process(const novelty_fft_t *fft, float *data)
{
    reorder(data);

    // Each pass joins pairs of small FFTs into one twice as long: 1 + 1 = 2, 2 + 2 = 4,
    // and so on up to the whole window
    for (int half = 1; half < STFT_WINDOW_SAMPLES; half *= 2) {
        int table_step = STFT_WINDOW_SAMPLES / (2 * half);

        for (int start = 0; start < STFT_WINDOW_SAMPLES; start += 2 * half) {
            for (int k = 0; k < half; k++) {
                float *a = &data[2 * (start + k)];        // from the first small FFT
                float *b = &data[2 * (start + k + half)]; // from the second

                // Turn b by an angle of -2 * pi * k / (2 * half)
                float c = fft->cos_table[k * table_step];
                float s = fft->sin_table[k * table_step];
                float re = b[0] * c + b[1] * s;
                float im = b[1] * c - b[0] * s;

                // The sum gives bin k of the joined FFT, the difference bin k + half
                b[0] = a[0] - re;
                b[1] = a[1] - im;
                a[0] += re;
                a[1] += im;
            }
        }
    }
}
