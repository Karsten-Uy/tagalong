/*

Unit tests for novelty_fft.c. They run on a computer, not the board.
From esp32/:

  make ut_novelty_fft

*/

#include "novelty_fft_priv.h"
#include "dsp_math.h"
#include "unity.h"
#include <math.h>
#include <stdint.h>
#include <string.h>

#define N STFT_WINDOW_SAMPLES

static novelty_fft_t fft;
static float data[2 * N];

// Unity runs this before each test, so every test starts with silence
void setUp(void)
{
    novelty_fft_init(&fft);
    memset(data, 0, sizeof(data));
}

void tearDown(void) {}

// Repeatable noise from -1 to 1
static float noise(void)
{
    static uint32_t state = 1;
    state = state * 1664525u + 1013904223u;
    return (float)(state >> 8) / 8388608.0f - 1.0f;
}

// Every bin must be 0, except bin and its mirror image
static void check_only_bin(int bin, float re, float im)
{
    for (int k = 0; k < N; k++) {
        float want_re = k == bin || k == N - bin ? re : 0.0f;
        float want_im = k == bin ? im : k == N - bin ? -im : 0.0f;
        TEST_ASSERT_FLOAT_WITHIN(0.001f, want_re, data[2 * k]);
        TEST_ASSERT_FLOAT_WITHIN(0.001f, want_im, data[2 * k + 1]);
    }
}

/*
  Overview:        A click contains every frequency equally.
  In scope:        That every bin gets a value, and the scale
  Out of scope:    The order of the bins (test_cosine_and_sine)
  Stimulus:        1 at the first sample, 0 everywhere else
  Pass conditions: re is 1 and im is 0 in every bin
*/
static void test_click_is_flat(void)
{
    data[0] = 1.0f;
    novelty_fft_process(&fft, data);
    for (int k = 0; k < N; k++) {
        TEST_ASSERT_FLOAT_WITHIN(1e-6f, 1.0f, data[2 * k]);
        TEST_ASSERT_FLOAT_WITHIN(1e-6f, 0.0f, data[2 * k + 1]);
    }
}

/*
  Overview:        A steady tone lands in its own bin, with the right sign.
  In scope:        The order of the bins, the scale, and re and im
  Out of scope:    Tones between two bins (test_matches_definition)
  Stimulus:        A cosine, then a sine, on bin 1, 10, 100 and 511
  Pass conditions: N / 2 in re for the cosine and -N / 2 in im for the sine, and
                   0 in every other bin, all within 0.001
*/
static void test_cosine_and_sine(void)
{
    const int bins[] = {1, 10, 100, N / 2 - 1};
    for (int t = 0; t < 4; t++) {
        for (int i = 0; i < N; i++) {
            // % N keeps the angle small, where cosf is most accurate
            data[2 * i] = cosf(TWO_PI * (float)(bins[t] * i % N) / N);
            data[2 * i + 1] = 0.0f;
        }
        novelty_fft_process(&fft, data);
        check_only_bin(bins[t], N / 2.0f, 0.0f);

        for (int i = 0; i < N; i++) {
            data[2 * i] = sinf(TWO_PI * (float)(bins[t] * i % N) / N);
            data[2 * i + 1] = 0.0f;
        }
        novelty_fft_process(&fft, data);
        check_only_bin(bins[t], 0.0f, -N / 2.0f);
    }
}

/*
  Overview:        The FFT gives the same answer as the slow, direct sum it stands for.
  In scope:        Every bin at once, for sound with every frequency in it
  Out of scope:    Speed
  Stimulus:        Noise from -1 to 1, in both re and im
  Pass conditions: Every bin within 0.001 of the direct sum. Typical values are
                   around 26
*/
static void test_matches_definition(void)
{
    static float input[2 * N];
    for (int i = 0; i < 2 * N; i++) input[i] = data[i] = noise();
    novelty_fft_process(&fft, data);

    for (int k = 0; k < N; k++) {
        double re = 0.0, im = 0.0;
        for (int i = 0; i < N; i++) {
            double angle = 2.0 * 3.14159265358979324 * (double)(k * i % N) / N;
            re += input[2 * i] * cos(angle) + input[2 * i + 1] * sin(angle);
            im += input[2 * i + 1] * cos(angle) - input[2 * i] * sin(angle);
        }
        TEST_ASSERT_FLOAT_WITHIN(0.001f, (float)re, data[2 * k]);
        TEST_ASSERT_FLOAT_WITHIN(0.001f, (float)im, data[2 * k + 1]);
    }
}

/*
  Overview:        One frame leaves nothing behind for the next.
  In scope:        Using the same FFT many times
  Out of scope:    What the novelty keeps between frames
  Stimulus:        The same noise twice, with silence in between
  Pass conditions: Silence gives exactly 0, and both results are identical
*/
static void test_frames_are_independent(void)
{
    static float input[2 * N], first[2 * N];
    for (int i = 0; i < N; i++) input[2 * i] = noise();

    memcpy(first, input, sizeof(first));
    novelty_fft_process(&fft, first);

    novelty_fft_process(&fft, data);
    for (int i = 0; i < 2 * N; i++) TEST_ASSERT_TRUE(data[i] == 0.0f);

    memcpy(data, input, sizeof(data));
    novelty_fft_process(&fft, data);
    TEST_ASSERT_EQUAL_MEMORY(first, data, sizeof(data));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_click_is_flat);
    RUN_TEST(test_cosine_and_sine);
    RUN_TEST(test_matches_definition);
    RUN_TEST(test_frames_are_independent);
    return UNITY_END();
}
