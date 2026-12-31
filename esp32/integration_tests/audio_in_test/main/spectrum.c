#include "spectrum.h"
#include <math.h>

#define TWO_PI         6.28318531f
#define LOWEST_HZ      30.0f  // below this is drift, not a pitch
#define SPIKE_GAP_SEC  0.0005f // samples closer than this belong to the same spike

/**
  Fourier transform, in place.

  @param re      Real parts
  @param im      Imaginary parts
  @param length  Number of values; a power of 2
 */
static void fft(float *re, float *im, int length)
{
    // Put the values in bit-reversed order
    for (int i = 1, j = 0; i < length; i++) {
        int bit = length >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) {
            float swap = re[i]; re[i] = re[j]; re[j] = swap;
            swap = im[i]; im[i] = im[j]; im[j] = swap;
        }
    }

    // Join pairs into longer and longer transforms
    for (int size = 2; size <= length; size *= 2) {
        int half = size / 2;
        for (int k = 0; k < half; k++) {
            float c = cosf(TWO_PI * (float)k / (float)size);
            float s = -sinf(TWO_PI * (float)k / (float)size);
            for (int a = k; a < length; a += size) {
                int b = a + half;
                float x = re[b] * c - im[b] * s;
                float y = re[b] * s + im[b] * c;
                re[b] = re[a] - x;
                im[b] = im[a] - y;
                re[a] += x;
                im[a] += y;
            }
        }
    }
}

int spectrum_find_tones(float *re, float *im, int length, float sample_rate_hz, tone_t *tones,
                        int max_tones)
{
    // Fade the ends (a Hann window), so that a pitch does not smear over the others
    for (int i = 0; i < length; i++) {
        re[i] *= 0.5f - 0.5f * cosf(TWO_PI * (float)i / (float)length);
        im[i] = 0.0f;
    }
    fft(re, im, length);

    // Reuse re for the levels. The window halves them, and sqrt(2) makes them rms
    int half = length / 2;
    for (int k = 0; k < half; k++) {
        re[k] = hypotf(re[k], im[k]) * 4.0f / ((float)length * sqrtf(2.0f));
    }

    // Keep the highest peaks, strongest first
    int found = 0;
    for (int k = (int)(LOWEST_HZ * (float)length / sample_rate_hz) + 1; k < half - 1; k++) {
        if (re[k] <= re[k - 1] || re[k] < re[k + 1]) continue;
        int place = found;
        while (place > 0 && tones[place - 1].rms < re[k]) place--;
        if (place == max_tones) continue;
        if (found < max_tones) found++;
        for (int i = found - 1; i > place; i--) tones[i] = tones[i - 1];
        tones[place] = (tone_t){(float)k * sample_rate_hz / (float)length, re[k]};
    }
    return found;
}

float spectrum_spike_rate(const float *samples, int length, float sample_rate_hz, float threshold)
{
    int gap = (int)(SPIKE_GAP_SEC * sample_rate_hz);
    int count = 0;
    int last = -gap - 1;
    for (int i = 0; i < length; i++) {
        if (fabsf(samples[i]) <= threshold) continue;
        if (i - last > gap) count++;
        last = i;
    }
    return (float)count * sample_rate_hz / (float)length;
}
