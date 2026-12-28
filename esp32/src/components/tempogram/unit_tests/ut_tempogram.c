/*

Unit tests for tempogram.c: the parts working together. They run on a computer, not
the board. From esp32/:

  make ut_tempogram

*/

#include "tempogram.h"
#include "unity.h"
#include <math.h>

// The real settings
#define FRAME_SEC     (256.0f / 44100.0f)
#define UPDATE_FRAMES 64
#define WIN_FRAMES    861 // 5 s

static const tempogram_config_t config = {
    .frame_sec     = FRAME_SEC,
    .update_frames = UPDATE_FRAMES,
    .tempo_min_bpm = 60.0f,
    .tempo_max_bpm = 220.0f,
};

static tempogram_t *tempogram;
static tempogram_measurement_t meas;
static int frame; // the next frame

// Unity runs these before and after each test, so every test starts with an empty window
void setUp(void)
{
    tempogram = tempogram_create(&config);
    TEST_ASSERT_NOT_NULL(tempogram);
    frame = 0;
}

void tearDown(void)
{
    tempogram_destroy(tempogram);
}

static double beats_at(double at_frame, double bpm)
{
    return bpm / 60.0 * at_frame * 256.0 / 44100.0;
}

// Novelty with a short peak, 10 ms to each side, on every beat. Beat 0 is at frame 0
static float pulses(double bpm)
{
    double beats = beats_at(frame, bpm);
    double sec   = (beats - round(beats)) * 60.0 / bpm;
    return (float)(10.0 * exp(-0.5 * pow(sec / 0.01, 2.0)));
}

// Novelty that rises and falls slowly, like a wave
static float wave(double bpm)
{
    return (float)(5.0 + 5.0 * cos(2.0 * 3.14159265358979 * beats_at(frame, bpm)));
}

// Play for this long. Returns how many measurements there were
static int play(float (*shape)(double bpm), double bpm, float seconds)
{
    int count = 0;
    int end   = frame + (int)(seconds / FRAME_SEC);
    for (; frame < end; frame++) {
        if (tempogram_process(tempogram, shape(bpm), &meas)) count++;
    }
    return count;
}

/*
  Overview:        Settings that cannot work are refused.
  In scope:        Every check in tempogram_create
  Out of scope:    Running out of memory
  Stimulus:        The real settings with one of them wrong
  Pass conditions: NULL for each
*/
static void test_bad_settings(void)
{
    TEST_ASSERT_NULL(tempogram_create(NULL));

    const float bad_frame_sec[] = {0.0f, -1.0f, NAN, 0.003f, 100.0f}; // 0.003: window too long
    for (int i = 0; i < 5; i++) {
        tempogram_config_t bad = config;
        bad.frame_sec = bad_frame_sec[i];
        TEST_ASSERT_NULL(tempogram_create(&bad));
    }

    const int bad_update_frames[] = {0, -1, WIN_FRAMES + 1};
    for (int i = 0; i < 3; i++) {
        tempogram_config_t bad = config;
        bad.update_frames = bad_update_frames[i];
        TEST_ASSERT_NULL(tempogram_create(&bad));
    }

    const float bad_min[] = {0.0f, -60.0f, NAN, 220.0f};
    for (int i = 0; i < 4; i++) {
        tempogram_config_t bad = config;
        bad.tempo_min_bpm = bad_min[i];
        TEST_ASSERT_NULL(tempogram_create(&bad));
    }

    tempogram_config_t bad = config;
    bad.tempo_max_bpm = 400.0f; // too many bins
    TEST_ASSERT_NULL(tempogram_create(&bad));
}

/*
  Overview:        Measurements come at the right frames, with the right timestamps.
  In scope:        The return value, newest_frame, centre_age_frames, and leaving meas
                   alone when there is no measurement
  Out of scope:    What is measured
  Stimulus:        2000 frames of silence
  Pass conditions: The first on frame 860, then one every 64 frames
*/
static void test_timing(void)
{
    for (; frame < 2000; frame++) {
        meas.newest_frame = 12345;
        bool expected = frame >= WIN_FRAMES - 1 && (frame - (WIN_FRAMES - 1)) % UPDATE_FRAMES == 0;
        TEST_ASSERT_EQUAL(expected, tempogram_process(tempogram, 0.0f, &meas));
        TEST_ASSERT_EQUAL_UINT32(expected ? frame : 12345, meas.newest_frame);
        if (expected) TEST_ASSERT_TRUE(meas.centre_age_frames == 430.0f);
    }
}

/*
  Overview:        The tempo and beat phase are right.
  In scope:        Everything from the novelty to the measurement
  Out of scope:    Real music (model_tests/tempogram)
  Stimulus:        20 s of short peaks at 72, 100, 118.6 and 135 bpm
  Pass conditions: For every measurement, the tempo within 0.1 bpm, and the phase within
                   0.003 cycles of where the beat was at the centre of the window
*/
static void test_tempo_and_phase(void)
{
    const double tempos[] = {72.0, 100.0, 118.6, 135.0};
    for (int i = 0; i < 4; i++) {
        tearDown();
        setUp();
        int count = 0;
        for (; frame < 3445; frame++) {
            if (!tempogram_process(tempogram, pulses(tempos[i]), &meas)) continue;
            count++;
            TEST_ASSERT_FLOAT_WITHIN(0.1f, (float)tempos[i], meas.bpm);

            double centre = (double)meas.newest_frame - (double)meas.centre_age_frames;
            double off    = (double)meas.centre_phase - beats_at(centre, tempos[i]);
            TEST_ASSERT_FLOAT_WITHIN(0.003f, 0.0f, (float)(off - round(off)));
            TEST_ASSERT_TRUE(meas.centre_phase >= 0.0f && meas.centre_phase < 1.0f);
        }
        TEST_ASSERT_EQUAL(41, count);
    }
}

/*
  Overview:        The fastest tempo in the settings is included.
  In scope:        The number of bins
  Out of scope:    The slowest tempo, which is bin 0
  Stimulus:        A range of 60 to 100 bpm, and 10 s at 100
  Pass conditions: 100 bpm within 0.1
*/
static void test_fastest_tempo(void)
{
    tearDown();
    tempogram_config_t narrow = config;
    narrow.tempo_max_bpm = 100.0f;
    tempogram = tempogram_create(&narrow);
    TEST_ASSERT_NOT_NULL(tempogram);
    play(pulses, 100.0, 10.0f);
    TEST_ASSERT_FLOAT_WITHIN(0.1f, 100.0f, meas.bpm);
}

/*
  Overview:        The two tempograms correct each other.
  In scope:        Combining them with equal weight
  Out of scope:    The score itself, which is private
  Stimulus:        Short peaks at 70 bpm: the Fourier tempogram also finds 140, which is
                   more likely. Then a wave at 145 bpm: the ACF also finds 72.5, which is
                   more likely
  Pass conditions: 70, then 145, within 0.5 bpm
*/
static void test_both_are_used(void)
{
    play(pulses, 70.0, 10.0f);
    TEST_ASSERT_FLOAT_WITHIN(0.5f, 70.0f, meas.bpm);

    tearDown();
    setUp();
    play(wave, 145.0, 10.0f);
    TEST_ASSERT_FLOAT_WITHIN(0.5f, 145.0f, meas.bpm);
}

/*
  Overview:        After a reset, the next section is measured on its own, and not too early.
  In scope:        Emptying the window, and waiting until it is full again
  Out of scope:    When to call it (the tracker's state), and resetting the hold
                   (ut_tempogram_peak)
  Stimulus:        20 s at 100 bpm, a reset, then 4.9 s and another 3 s at 131. Then the same
                   with 1 s at 131 and no reset
  Pass conditions: With the reset, nothing for 4.9 s. Then 131, with 7 to 9 measurements in
                   3 s. 100 without
*/
static void test_reset(void)
{
    play(pulses, 100.0, 20.0f);
    tempogram_reset(tempogram);
    TEST_ASSERT_EQUAL(0, play(pulses, 131.0, 4.9f));
    int count = play(pulses, 131.0, 3.0f);
    TEST_ASSERT_TRUE(count >= 7 && count <= 9);
    TEST_ASSERT_FLOAT_WITHIN(1.0f, 131.0f, meas.bpm);

    tearDown();
    setUp();
    play(pulses, 100.0, 20.0f);
    play(pulses, 131.0, 1.0f);
    TEST_ASSERT_FLOAT_WITHIN(1.0f, 100.0f, meas.bpm);
}

/*
  Overview:        Silence is safe.
  In scope:        Dividing by the highest value when it is 0
  Out of scope:    Which tempo it gives, as it means nothing
  Stimulus:        10 s of silence, then 10 s at 100 bpm
  Pass conditions: In silence, a tempo and phase in range (NaN is not). Then 100 bpm
*/
static void test_silence(void)
{
    for (; frame < 1723; frame++) {
        if (!tempogram_process(tempogram, 0.0f, &meas)) continue;
        TEST_ASSERT_TRUE(meas.bpm >= 60.0f && meas.bpm <= 220.0f);
        TEST_ASSERT_TRUE(meas.centre_phase >= 0.0f && meas.centre_phase < 1.0f);
    }
    play(pulses, 100.0, 10.0f);
    TEST_ASSERT_FLOAT_WITHIN(0.1f, 100.0f, meas.bpm);
}

// Novelty with a peak on every beat, and a weaker one halfway: 90 or 180 bpm, both are fair
static float strums(double bpm)
{
    float on_beat = pulses(bpm);
    double beats  = beats_at(frame, bpm) + 0.5;
    double sec    = (beats - round(beats)) * 60.0 / bpm;
    return on_beat + (float)(8.0 * exp(-0.5 * pow(sec / 0.01, 2.0)));
}

/*
  Overview:        A hint decides between two tempos that both fit.
  In scope:        No hint, a hint that is a little off, a hint while it is steady at the other
                   tempo, and taking the hint away
  Out of scope:    The value for each tempo (ut_tempogram_peak)
  Stimulus:        Strums that fit both 90 and 180 bpm, with hints of 165, 200, 85 and 0
  Pass conditions: 90 without a hint, 180 with 165 and 200, and 90 with 85 and 0. Always on the
                   next measurement, because what was played is kept
*/
static void test_hint(void)
{
    play(strums, 90.0, 10.0f);
    TEST_ASSERT_FLOAT_WITHIN(0.5f, 90.0f, meas.bpm);

    const float hints[]  = {165.0f, 85.0f, 200.0f, 0.0f};
    const float wanted[] = {180.0f, 90.0f, 180.0f, 90.0f};
    for (int i = 0; i < 4; i++) {
        tempogram_set_hint(tempogram, hints[i]);
        TEST_ASSERT_EQUAL(1, play(strums, 90.0, 0.375f));
        TEST_ASSERT_FLOAT_WITHIN(0.5f, wanted[i], meas.bpm);
        play(strums, 90.0, 5.0f);
        TEST_ASSERT_FLOAT_WITHIN(0.5f, wanted[i], meas.bpm);
    }
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_bad_settings);
    RUN_TEST(test_timing);
    RUN_TEST(test_tempo_and_phase);
    RUN_TEST(test_fastest_tempo);
    RUN_TEST(test_both_are_used);
    RUN_TEST(test_reset);
    RUN_TEST(test_silence);
    RUN_TEST(test_hint);
    return UNITY_END();
}
