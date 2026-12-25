/*

Unit tests for tempogram_acf.c. They run on a computer, not the board.
From esp32/:

  make ut_tempogram_acf

*/

#include "tempogram_acf_priv.h"
#include "unity.h"
#include <stdint.h>

// The real settings: 8 s of frames, and 60 to 220 bpm
#define FRAME_SEC  (256.0f / 44100.0f)
#define WIN_FRAMES 1378
#define BINS       161

static const tempogram_grid_t grid = {.min_bpm = 60.0f, .bins = BINS};

static tempogram_acf_t acf;
static float novelty[WIN_FRAMES];
static float score[BINS];

// Unity runs this before each test, so every test starts with silence
void setUp(void)
{
    tempogram_acf_init(&acf, &grid, WIN_FRAMES, FRAME_SEC);
    for (int i = 0; i < WIN_FRAMES; i++) novelty[i] = 0.0f;
}

void tearDown(void) {}

// 1 every so many frames, starting at the oldest one. Returns how many
static int add_pulses(int every)
{
    int count = 0;
    for (int i = 0; i < WIN_FRAMES; i += every) {
        novelty[i] = 1.0f;
        count++;
    }
    return count;
}

static double lag_to_bpm(int lag)
{
    return 60.0 * 44100.0 / 256.0 / lag;
}

/*
  Overview:        The lags cover the whole tempo range.
  In scope:        lag_min and lag_max
  Out of scope:    Ranges that do not fit, which stop the program
  Stimulus:        60 to 220 bpm, which is 172.3 down to 46.98 frames per beat
  Pass conditions: Lags 46 to 173, as in the notebook
*/
static void test_lag_range(void)
{
    TEST_ASSERT_EQUAL(46, acf.lag_min);
    TEST_ASSERT_EQUAL(173, acf.lag_max);
}

/*
  Overview:        Slow tempos are not penalised for having fewer pairs of frames.
  In scope:        Dividing by the number of pairs
  Out of scope:    Novelty with a beat
  Stimulus:        A constant novelty of 2
  Pass conditions: 4 (2 times 2) at every tempo, within 0.001
*/
static void test_constant_is_flat(void)
{
    for (int i = 0; i < WIN_FRAMES; i++) novelty[i] = 2.0f;
    tempogram_acf_compute(&acf, novelty, score);
    for (int k = 0; k < BINS; k++) TEST_ASSERT_FLOAT_WITHIN(0.001f, 4.0f, score[k]);
}

/*
  Overview:        A tempo between two lags is read from the line between them.
  In scope:        Which lags are used, and the interpolation
  Out of scope:    The first and last bins (test_matches_definition)
  Stimulus:        A pulse every 103 frames, which is 100.35 bpm. Only lag 103 gets
                   a value
  Pass conditions: 100 and 101 bpm, on each side of it, get the share worked out by
                   hand, within 0.1%. 99 and 102 bpm, past the next lags, get 0
*/
static void test_between_two_lags(void)
{
    int pulses = add_pulses(103);
    tempogram_acf_compute(&acf, novelty, score);

    double value = (pulses - 1) / (double)(WIN_FRAMES - 103);
    double share_100 = (100.0 - lag_to_bpm(104)) / (lag_to_bpm(103) - lag_to_bpm(104));
    double share_101 = (lag_to_bpm(102) - 101.0) / (lag_to_bpm(102) - lag_to_bpm(103));
    TEST_ASSERT_FLOAT_WITHIN(0.001f * (float)value, (float)(share_100 * value), score[40]);
    TEST_ASSERT_FLOAT_WITHIN(0.001f * (float)value, (float)(share_101 * value), score[41]);
    TEST_ASSERT_TRUE(score[39] == 0.0f);
    TEST_ASSERT_TRUE(score[42] == 0.0f);
}

/*
  Overview:        Half the tempo scores as high as the tempo itself.
  In scope:        Why the ACF alone is not enough
  Out of scope:    Choosing between the two (tempogram_peak.c)
  Stimulus:        A pulse every 60 frames, which is 172 bpm
  Pass conditions: Lag 120 (86 bpm) is within 1% of lag 60. Lag 90, which is not a whole
                   number of beats, is 0
*/
static void test_also_finds_half(void)
{
    add_pulses(60);
    tempogram_acf_compute(&acf, novelty, score);
    float at_tempo = acf.by_lag[60 - acf.lag_min];
    TEST_ASSERT_TRUE(at_tempo > 0.0f);
    TEST_ASSERT_FLOAT_WITHIN(0.01f * at_tempo, at_tempo, acf.by_lag[120 - acf.lag_min]);
    TEST_ASSERT_TRUE(acf.by_lag[90 - acf.lag_min] == 0.0f);
}

/*
  Overview:        A slowest tempo that is exactly a whole lag does not read past the end.
  In scope:        The last lag
  Out of scope:    The real settings, where 60 bpm falls between two lags
  Stimulus:        128 frames per second, so 60 bpm is exactly lag 128. A constant novelty
                   of 2, and a huge number in the slot after the last lag
  Pass conditions: 4 at 60 bpm, so the huge number was not used
*/
static void test_whole_slowest_lag(void)
{
    tempogram_acf_init(&acf, &grid, 1024, 1.0f / 128.0f);
    TEST_ASSERT_EQUAL(128, acf.lag_max);
    acf.by_lag[acf.lag_max - acf.lag_min + 1] = 1e12f;

    for (int i = 0; i < WIN_FRAMES; i++) novelty[i] = 2.0f;
    tempogram_acf_compute(&acf, novelty, score);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 4.0f, score[0]);
}

/*
  Overview:        Every bin matches the same steps done separately, in double.
  In scope:        All bins at once, with the first and last
  Out of scope:    Speed
  Stimulus:        Noise from 0 to 50. Computed twice, as nothing should be left over
  Pass conditions: Within 0.01. Typical values are around 625
*/
static void test_matches_definition(void)
{
    uint32_t state = 1;
    for (int i = 0; i < WIN_FRAMES; i++) {
        state = state * 1664525u + 1013904223u;
        novelty[i] = (float)(state >> 8) / 16777216.0f * 50.0f;
    }
    tempogram_acf_compute(&acf, novelty, score);
    tempogram_acf_compute(&acf, novelty, score);

    for (int k = 0; k < BINS; k++) {
        // The first lag that is slower than this bin, and the one before it
        double bpm = 60.0 + k;
        int slow = 47;
        while (lag_to_bpm(slow) > bpm) slow++;

        double value[2]; // of slow, then of slow - 1
        for (int side = 0; side < 2; side++) {
            int lag = slow - side;
            double sum = 0.0;
            for (int i = lag; i < WIN_FRAMES; i++) sum += (double)novelty[i] * novelty[i - lag];
            value[side] = sum / (WIN_FRAMES - lag);
        }
        double share = (bpm - lag_to_bpm(slow)) / (lag_to_bpm(slow - 1) - lag_to_bpm(slow));
        TEST_ASSERT_FLOAT_WITHIN(0.01f, (float)(value[0] * (1.0 - share) + value[1] * share), score[k]);
    }
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_lag_range);
    RUN_TEST(test_constant_is_flat);
    RUN_TEST(test_between_two_lags);
    RUN_TEST(test_also_finds_half);
    RUN_TEST(test_whole_slowest_lag);
    RUN_TEST(test_matches_definition);
    return UNITY_END();
}
