/*

Unit tests for tempogram_peak.c. They run on a computer, not the board.
From esp32/:

  make ut_tempogram_peak

*/

#include "tempogram_peak_priv.h"
#include "unity.h"
#include <math.h>

// The real settings: 60 to 220 bpm
#define MIN_BPM 60
#define BINS    161

static const tempogram_grid_t grid = {.min_bpm = MIN_BPM, .bins = BINS};

static tempogram_peak_t peak;
static float score[BINS];
static float power[BINS];

static void clear_score(void)
{
    for (int i = 0; i < BINS; i++) score[i] = 0.0f;
}

// Unity runs this before each test, so every test starts with no last tempo and silence
void setUp(void)
{
    tempogram_peak_init(&peak, &grid);
    clear_score();
}

void tearDown(void) {}

// A triangle that falls to 0 over 4 bpm to each side
static void add_peak(int bpm, float height)
{
    for (int away = -3; away <= 3; away++) {
        int bin = bpm - MIN_BPM + away;
        if (bin < 0 || bin >= BINS) continue;
        score[bin] = fmaxf(score[bin], height * (1.0f - fabsf((float)away) / 4.0f));
    }
}

static int select_bpm(void)
{
    return MIN_BPM + tempogram_peak_select(&peak, score);
}

// Select this tempo several times, with no other peaks, then clear the score
static void play(int bpm, int updates)
{
    clear_score();
    add_peak(bpm, 1.0f);
    for (int i = 0; i < updates; i++) TEST_ASSERT_EQUAL(bpm, select_bpm());
    clear_score();
}

/*
  Overview:        The bias is highest at 100 bpm, and falls on both sides.
  In scope:        The bias of each bin
  Out of scope:    How it is used
  Stimulus:        The real tempo range
  Pass conditions: The values worked out by hand at 60, 100, 150 and 200 bpm, within 0.0001
*/
static void test_bias(void)
{
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.1139f, peak.bias[60 - MIN_BPM]);
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 1.0f, peak.bias[100 - MIN_BPM]);
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.2544f, peak.bias[150 - MIN_BPM]);
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.0183f, peak.bias[200 - MIN_BPM]);
}

/*
  Overview:        The most likely tempo can be moved.
  In scope:        The bias around another centre, and forgetting the last choice
  Out of scope:    Choosing with it (ut_tempogram, test_hint)
  Stimulus:        A steady 100 bpm, then a centre of 200 bpm
  Pass conditions: 1 at 200, and at 100 (an octave away) the same as 200 had before. No last
                   choice
*/
static void test_set_centre(void)
{
    play(100, 12);
    tempogram_peak_set_centre(&peak, 200.0f);
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 1.0f, peak.bias[200 - MIN_BPM]);
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 0.0183f, peak.bias[100 - MIN_BPM]);
    TEST_ASSERT_EQUAL(-1, peak.last_bin);
}

/*
  Overview:        Half or double the top peak is chosen if it is more likely.
  In scope:        The octave candidate, and how far it looks to each side
  Out of scope:    The strong candidate: the right peak is too weak for it here
  Stimulus:        A top peak at 200 bpm with a weak one at 98, then with one at 102. Then
                   a top peak at 62 with a weak one at 124
  Pass conditions: 98 and 102, which are 2 bins to each side of half. Then 124
*/
static void test_half_and_double(void)
{
    add_peak(200, 1.0f);
    add_peak(98, 0.3f);
    TEST_ASSERT_EQUAL(98, select_bpm());

    tempogram_peak_reset(&peak);
    clear_score();
    add_peak(200, 1.0f);
    add_peak(102, 0.3f);
    TEST_ASSERT_EQUAL(102, select_bpm());

    tempogram_peak_reset(&peak);
    clear_score();
    add_peak(62, 1.0f);
    add_peak(124, 0.3f);
    TEST_ASSERT_EQUAL(124, select_bpm());
}

/*
  Overview:        A 3:2 mistake is corrected.
  In scope:        The strong candidate, and choosing it over the octave one
  Out of scope:    Half and double
  Stimulus:        A top peak at 150 bpm, and a weaker one at 100
  Pass conditions: 100
*/
static void test_three_to_two(void)
{
    add_peak(150, 1.0f);
    add_peak(100, 0.7f);
    TEST_ASSERT_EQUAL(100, select_bpm());
}

/*
  Overview:        The bias cannot make a weak peak win.
  In scope:        PEAK_KEEP_FRAC and PEAK_MAX_COUNT
  Out of scope:    Half and double, which may be weak
  Stimulus:        A top peak at 150 bpm, with one at 100 that is below half of it. Then
                   one at 100 that is above half, but only the fifth strongest
  Pass conditions: 150 both times. 100 once it is the fourth strongest
*/
static void test_weak_peaks_are_ignored(void)
{
    add_peak(150, 1.0f);
    add_peak(100, 0.45f);
    TEST_ASSERT_EQUAL(150, select_bpm());

    tempogram_peak_reset(&peak);
    clear_score();
    add_peak(100, 0.6f);
    add_peak(150, 1.0f);
    add_peak(180, 0.7f);
    add_peak(200, 0.9f);
    add_peak(215, 0.8f);
    TEST_ASSERT_EQUAL(150, select_bpm());

    tempogram_peak_reset(&peak);
    clear_score();
    add_peak(100, 0.6f);
    add_peak(150, 1.0f);
    add_peak(200, 0.9f);
    add_peak(215, 0.8f);
    TEST_ASSERT_EQUAL(100, select_bpm());
}

/*
  Overview:        A jump away from a steady tempo is refused, but not from a new one.
  In scope:        HOLD_MIN_UPDATES, and following the steady tempo's peak
  Out of scope:    When a steady tempo may change (the next two tests)
  Stimulus:        100 bpm for 8 updates, then 150. Then 100 for 9 updates, then 150
                   for 20, while a weak peak stays at 101
  Pass conditions: 150 after 8 updates. After 9, always 101
*/
static void test_hold_refuses_a_jump(void)
{
    play(100, HOLD_MIN_UPDATES);
    add_peak(150, 1.0f);
    add_peak(101, 0.3f);
    TEST_ASSERT_EQUAL(150, select_bpm());

    tempogram_peak_reset(&peak);
    play(100, HOLD_MIN_UPDATES + 1); // the first one does not count
    add_peak(150, 1.0f);
    add_peak(101, 0.3f);
    for (int i = 0; i < 20; i++) TEST_ASSERT_EQUAL(101, select_bpm());
}

/*
  Overview:        A steady tempo may change once its peak is gone, or after a reset.
  In scope:        Letting go of the hold
  Out of scope:    A much stronger new peak (the next test)
  Stimulus:        A steady 100 bpm, then only 150. Then a steady 100, a reset, and 150
                   while a weak peak stays at 100
  Pass conditions: 150 both times
*/
static void test_hold_lets_go(void)
{
    play(100, 20);
    add_peak(150, 1.0f);
    TEST_ASSERT_EQUAL(150, select_bpm());

    tempogram_peak_reset(&peak);
    play(100, 20);
    tempogram_peak_reset(&peak);
    add_peak(150, 1.0f);
    add_peak(100, 0.3f);
    TEST_ASSERT_EQUAL(150, select_bpm());
}

/*
  Overview:        A steady tempo may change if the new one is much better.
  In scope:        HOLD_GAIN, after the bias
  Out of scope:    A steady tempo whose peak is gone
  Stimulus:        A steady 200 bpm, then 150 as well. After the bias, 150 is 15.4 times
                   better, then 17.4 times
  Pass conditions: 200, then 150
*/
static void test_hold_gain(void)
{
    play(200, 20);
    add_peak(150, 1.0f);
    add_peak(200, 0.9f);
    TEST_ASSERT_EQUAL(200, select_bpm());

    clear_score();
    add_peak(150, 1.0f);
    add_peak(200, 0.8f);
    TEST_ASSERT_EQUAL(150, select_bpm());
}

/*
  Overview:        Silence is safe.
  In scope:        A score with no peaks
  Out of scope:    Which tempo it gives, as it means nothing
  Stimulus:        A score of 0 everywhere, before and after a steady tempo
  Pass conditions: A bin inside the grid
*/
static void test_silence(void)
{
    for (int i = 0; i < 2; i++) {
        int bin = tempogram_peak_select(&peak, score);
        TEST_ASSERT_TRUE(bin >= 0 && bin < BINS);
        play(100, 20);
    }
}

/*
  Overview:        The exact tempo is found between two bins.
  In scope:        The climb, its limit, and the parabola
  Out of scope:    The first and last bins (the next test)
  Stimulus:        A parabola with its top at 93.3 bpm, starting 3 bins below, 3 above,
                   and 4 above
  Pass conditions: 93.3 within 0.001 and the bin of 93. From 4 bins away, the chosen bin
                   is kept as it is
*/
static void test_refine_between_bins(void)
{
    for (int i = 0; i < BINS; i++) {
        float away = (float)(MIN_BPM + i) - 93.3f;
        power[i] = fmaxf(0.0f, 100.0f - away * away);
    }

    float bpm = 0.0f;
    TEST_ASSERT_EQUAL(93 - MIN_BPM, tempogram_peak_refine(&grid, power, 90 - MIN_BPM, &bpm));
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 93.3f, bpm);

    bpm = 0.0f;
    TEST_ASSERT_EQUAL(93 - MIN_BPM, tempogram_peak_refine(&grid, power, 96 - MIN_BPM, &bpm));
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 93.3f, bpm);

    TEST_ASSERT_EQUAL(97 - MIN_BPM, tempogram_peak_refine(&grid, power, 97 - MIN_BPM, &bpm));
    TEST_ASSERT_TRUE(bpm == 97.0f);
}

/*
  Overview:        A peak at either end of the grid is not refined, and nothing outside
                   the grid is read.
  In scope:        The first and last bins
  Out of scope:    Everything in between
  Stimulus:        The highest power at 60 bpm, then at 220, with a huge number just
                   outside the grid
  Pass conditions: Exactly 60, then exactly 220
*/
static void test_refine_at_the_ends(void)
{
    float  padded[BINS + 2];
    float *inside = &padded[1];
    float  bpm    = 0.0f;
    padded[0]        = 1e12f;
    padded[BINS + 1] = 1e12f;

    for (int i = 0; i < BINS; i++) inside[i] = (float)(BINS - i);
    TEST_ASSERT_EQUAL(0, tempogram_peak_refine(&grid, inside, 2, &bpm));
    TEST_ASSERT_TRUE(bpm == 60.0f);

    for (int i = 0; i < BINS; i++) inside[i] = (float)i;
    TEST_ASSERT_EQUAL(BINS - 1, tempogram_peak_refine(&grid, inside, BINS - 3, &bpm));
    TEST_ASSERT_TRUE(bpm == 220.0f);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_bias);
    RUN_TEST(test_set_centre);
    RUN_TEST(test_half_and_double);
    RUN_TEST(test_three_to_two);
    RUN_TEST(test_weak_peaks_are_ignored);
    RUN_TEST(test_hold_refuses_a_jump);
    RUN_TEST(test_hold_lets_go);
    RUN_TEST(test_hold_gain);
    RUN_TEST(test_silence);
    RUN_TEST(test_refine_between_bins);
    RUN_TEST(test_refine_at_the_ends);
    return UNITY_END();
}
