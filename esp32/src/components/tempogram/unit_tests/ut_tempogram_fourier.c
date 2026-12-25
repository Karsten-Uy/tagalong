/*

Unit tests for tempogram_fourier.c. They run on a computer, not the board.
From esp32/:

  make ut_tempogram_fourier

*/

#include "dsp_math.h"
#include "tempogram_fourier_priv.h"
#include "unity.h"
#include <math.h>
#include <stdint.h>
#include <stdlib.h>

// The real settings: 8 s of frames, and 60 to 220 bpm
#define FRAME_SEC  (256.0f / 44100.0f)
#define WIN_FRAMES 1378
#define BINS       161

static const tempogram_grid_t grid = {.min_bpm = 60.0f, .bins = BINS};

static tempogram_fourier_t fourier;
static float novelty[WIN_FRAMES];
static float re[BINS];
static float im[BINS];

// Unity runs this before each test
void setUp(void)
{
    tempogram_fourier_init(&fourier, &grid, WIN_FRAMES, FRAME_SEC);
}

void tearDown(void) {}

// Novelty that rises and falls smoothly from 0 to 2, once per beat. phase is where in the
// beat the oldest frame is, in cycles; 0 = on a beat
static void fill_with_wave(int bpm, float phase)
{
    for (int m = 0; m < WIN_FRAMES; m++) {
        float beats = (float)bpm / 60.0f * FRAME_SEC * (float)m + phase;
        novelty[m] = 1.0f + cosf(TWO_PI * dsp_wrap_phase(beats));
    }
}

static float magnitude(int bin)
{
    return sqrtf(re[bin] * re[bin] + im[bin] * im[bin]);
}

/*
  Overview:        A beat gives a peak at its own tempo, of the right height.
  In scope:        Which bin is which tempo, and the scale
  Out of scope:    Tempos between two bins (tempogram_peak.c)
  Stimulus:        A smooth wave at 60, 100, 137 and 220 bpm
  Pass conditions: The highest bin is at that tempo, within 1% of a quarter of the
                   window (half from the Hann window, half from splitting the wave)
*/
static void test_peak_at_the_tempo(void)
{
    const int tempos[] = {60, 100, 137, 220};
    for (int t = 0; t < 4; t++) {
        fill_with_wave(tempos[t], 0.0f);
        tempogram_fourier_compute(&fourier, novelty, re, im);

        int best = 0;
        for (int k = 1; k < BINS; k++) {
            if (magnitude(k) > magnitude(best)) best = k;
        }
        TEST_ASSERT_EQUAL(tempos[t] - 60, best);
        TEST_ASSERT_FLOAT_WITHIN(0.01f * WIN_FRAMES / 4.0f, WIN_FRAMES / 4.0f, magnitude(best));
    }
}

/*
  Overview:        re and im give the beat phase at the oldest frame.
  In scope:        The signs of re and im, which the tracker's timing depends on
  Out of scope:    Moving the phase to the window's centre (tempogram.c)
  Stimulus:        100 bpm, starting at 8 different points of the beat
  Pass conditions: atan2(im, re) is that phase, within 0.002 cycles
*/
static void test_phase_at_the_oldest_frame(void)
{
    for (int eighth = 0; eighth < 8; eighth++) {
        float phase = (float)eighth / 8.0f;
        fill_with_wave(100, phase);
        tempogram_fourier_compute(&fourier, novelty, re, im);

        float error = atan2f(im[40], re[40]) / TWO_PI - phase;
        TEST_ASSERT_FLOAT_WITHIN(0.002f, 0.0f, error - roundf(error));
    }
}

/*
  Overview:        A beat does not show up at tempos far away from it.
  In scope:        What the Hann window is for
  Out of scope:    Double the tempo, which real beats do show up at
  Stimulus:        A smooth wave at 137 bpm
  Pass conditions: Below 3% of the peak at every tempo 15 bpm or more away. Without the
                   Hann window it would be about 20%
*/
static void test_other_tempos_are_low(void)
{
    fill_with_wave(137, 0.3f);
    tempogram_fourier_compute(&fourier, novelty, re, im);
    for (int k = 0; k < BINS; k++) {
        if (abs(k - 77) >= 15) TEST_ASSERT_TRUE(magnitude(k) < 0.03f * magnitude(77));
    }
}

/*
  Overview:        The result is the sum described in tempogram_fourier_priv.h.
  In scope:        Every bin, and turning the wave a step at a time, which could drift
  Out of scope:    Speed
  Stimulus:        Noise from 0 to 50. Computed twice, as nothing should be left over
  Pass conditions: Within 0.1 of the sum worked out directly with cos and sin. The
                   largest values are in the hundreds
*/
static void test_matches_definition(void)
{
    uint32_t state = 1;
    for (int m = 0; m < WIN_FRAMES; m++) {
        state = state * 1664525u + 1013904223u;
        novelty[m] = (float)(state >> 8) / 16777216.0f * 50.0f;
    }
    tempogram_fourier_compute(&fourier, novelty, re, im);
    tempogram_fourier_compute(&fourier, novelty, re, im);

    const double two_pi = 6.28318530717958648;
    for (int k = 0; k < BINS; k++) {
        double sum_re = 0.0, sum_im = 0.0;
        for (int m = 0; m < WIN_FRAMES; m++) {
            double x = novelty[m] * (0.5 - 0.5 * cos(two_pi * m / WIN_FRAMES));
            double angle = two_pi * (60 + k) / 60.0 * (256.0 / 44100.0) * m;
            sum_re += x * cos(angle);
            sum_im -= x * sin(angle);
        }
        TEST_ASSERT_FLOAT_WITHIN(0.1f, (float)sum_re, re[k]);
        TEST_ASSERT_FLOAT_WITHIN(0.1f, (float)sum_im, im[k]);
    }
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_peak_at_the_tempo);
    RUN_TEST(test_phase_at_the_oldest_frame);
    RUN_TEST(test_other_tempos_are_low);
    RUN_TEST(test_matches_definition);
    return UNITY_END();
}
