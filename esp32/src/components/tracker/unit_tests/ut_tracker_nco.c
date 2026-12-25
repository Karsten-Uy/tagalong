/*

Unit tests for tracker_nco.c. They run on a computer, not the board. From esp32/:

  make ut_tracker_nco

*/

#include "tracker_nco_priv.h"
#include "unity.h"
#include <math.h>

#define FRAME_SEC (256.0f / 44100.0f) // same as model/tempogram.ipynb
#define TEMPO_MIN 60.0f
#define TEMPO_MAX 220.0f

static tracker_nco_t nco;

// Unity runs this before each test, so every test starts with a stopped NCO
void setUp(void)
{
    tracker_nco_init(&nco, FRAME_SEC, TEMPO_MIN, TEMPO_MAX);
}

void tearDown(void) {}

// Tick until the next beat. Returns the time from the first tick to the beat
// itself in seconds, or -1 if there is none within 1000 frames (5.8 s).
static float time_to_beat(void)
{
    for (int k = 1; k <= 1000; k++) {
        if (tracker_nco_tick(&nco)) return k * FRAME_SEC - nco.phase / (nco.bpm / 60.0f);
    }
    return -1.0f;
}

/*
  Overview:        A new NCO is silent until it is locked.
  In scope:        init, is_running, and tick and adjust_bpm while stopped
  Out of scope:    Stopping an NCO that was running (test_reset)
  Stimulus:        1000 ticks, then a +100 bpm nudge, with no lock
  Pass conditions: No beats, and it never reports running
*/
static void test_stopped_until_locked(void)
{
    TEST_ASSERT_FALSE(tracker_nco_is_running(&nco));
    TEST_ASSERT_EQUAL_FLOAT(-1.0f, time_to_beat());

    tracker_nco_adjust_bpm(&nco, 100.0f);
    TEST_ASSERT_FALSE(tracker_nco_is_running(&nco));
}

/*
  Overview:        Beats stay on time over a long run, so float phase is accurate enough.
  In scope:        tick at a steady tempo
  Out of scope:    Other tempos, and corrections while running
  Stimulus:        Lock at phase 0, 100 bpm, then 10 minutes of ticks
  Pass conditions: 1000 beats (999 if the last lands just after the end), each
                   within 5 ms of n * 0.6 s
*/
static void test_beat_spacing(void)
{
    tracker_nco_lock(&nco, 0.0f, 100.0f);

    // Doubles here, so that the test's own rounding does not count as drift
    int beats = 0;
    int frames = (int)(600.0f / FRAME_SEC);
    double worst = 0.0;
    for (int k = 1; k <= frames; k++) {
        if (!tracker_nco_tick(&nco)) continue;
        beats++;
        double t = k * (double)FRAME_SEC - (double)nco.phase * 0.6;
        worst = fmax(worst, fabs(t - beats * 0.6));
    }
    TEST_ASSERT_INT_WITHIN(1, 999, beats);
    TEST_ASSERT_FLOAT_WITHIN(0.005f, 0.0f, (float)worst);
}

/*
  Overview:        Lock starts the NCO at the phase it is given.
  In scope:        lock, and the time to the first beat after it
  Out of scope:    Phases outside 0 to 1 (test_lock_wraps_phase)
  Stimulus:        Lock at phase 0.25, 100 bpm, then tick to the first beat
  Pass conditions: Running, and the beat comes after 0.75 of a beat: 0.45 s
*/
static void test_lock_phase(void)
{
    tracker_nco_lock(&nco, 0.25f, 100.0f);
    TEST_ASSERT_TRUE(tracker_nco_is_running(&nco));
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, 0.45f, time_to_beat());
}

/*
  Overview:        Lock accepts any phase and wraps it to 0 to 1.
  In scope:        Negative phases, and phases above 1
  Out of scope:    Beat timing after the lock (test_lock_phase)
  Stimulus:        Locks at -0.25, 2.25 and -1e-9 (which rounds up to 1 in float)
  Pass conditions: Phase is 0.75, then 0.25, then at least 0 and below 1
*/
static void test_lock_wraps_phase(void)
{
    tracker_nco_lock(&nco, -0.25f, 100.0f);
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, 0.75f, nco.phase);
    tracker_nco_lock(&nco, 2.25f, 100.0f);
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, 0.25f, nco.phase);
    tracker_nco_lock(&nco, -1e-9f, 100.0f);
    TEST_ASSERT_TRUE(nco.phase >= 0.0f && nco.phase < 1.0f);
}

/*
  Overview:        A forward correction past a beat fires that beat exactly once.
  In scope:        adjust_phase upwards, including by more than a whole beat
  Out of scope:    Backward corrections (test_phase_pulled_below_zero)
  Stimulus:        Phase 0.95 nudged by +0.1, then phase 0.5 nudged by +2
  Pass conditions: Each time, a beat on the next tick and none on the one after,
                   with phase back within 0 to 1
*/
static void test_phase_pushed_past_one(void)
{
    tracker_nco_lock(&nco, 0.95f, 100.0f);
    tracker_nco_adjust_phase(&nco, 0.1f);
    TEST_ASSERT_TRUE(tracker_nco_tick(&nco));
    TEST_ASSERT_FALSE(tracker_nco_tick(&nco));

    tracker_nco_lock(&nco, 0.5f, 100.0f);
    tracker_nco_adjust_phase(&nco, 2.0f);
    TEST_ASSERT_TRUE(tracker_nco_tick(&nco));
    TEST_ASSERT_TRUE(nco.phase >= 0.0f && nco.phase < 1.0f);
    TEST_ASSERT_FALSE(tracker_nco_tick(&nco));
}

/*
  Overview:        A backward correction just after a beat does not repeat that beat.
  In scope:        adjust_phase downwards, to below 0
  Out of scope:    Forward corrections (test_phase_pushed_past_one)
  Stimulus:        Phase 0.05 at 100 bpm, nudged by -0.1, then tick to the next beat
  Pass conditions: The next beat is 1.05 beats away: 0.63 s
*/
static void test_phase_pulled_below_zero(void)
{
    tracker_nco_lock(&nco, 0.05f, 100.0f);
    tracker_nco_adjust_phase(&nco, -0.1f);
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, 0.63f, time_to_beat());
}

/*
  Overview:        Tempo corrections change the beat rate and stay in range.
  In scope:        adjust_bpm while running, and both tempo limits
  Out of scope:    adjust_bpm while stopped (test_stopped_until_locked)
  Stimulus:        100 bpm nudged by +20, then by +1000, then by -1000
  Pass conditions: 120 bpm with a beat after 0.5 s, then the highest tempo, then
                   the lowest
*/
static void test_adjust_bpm(void)
{
    tracker_nco_lock(&nco, 0.0f, 100.0f);

    tracker_nco_adjust_bpm(&nco, 20.0f);
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, 120.0f, nco.bpm);
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, 0.5f, time_to_beat());

    tracker_nco_adjust_bpm(&nco, 1000.0f);
    TEST_ASSERT_EQUAL_FLOAT(TEMPO_MAX, nco.bpm);
    tracker_nco_adjust_bpm(&nco, -1000.0f);
    TEST_ASSERT_EQUAL_FLOAT(TEMPO_MIN, nco.bpm);
}

/*
  Overview:        Reset stops a running NCO.
  In scope:        reset, and tick after it
  Out of scope:    Locking again after a reset
  Stimulus:        Lock at phase 0.5, 100 bpm, reset, then 1000 ticks
  Pass conditions: Not running, and no beats
*/
static void test_reset(void)
{
    tracker_nco_lock(&nco, 0.5f, 100.0f);
    tracker_nco_reset(&nco);
    TEST_ASSERT_FALSE(tracker_nco_is_running(&nco));
    TEST_ASSERT_EQUAL_FLOAT(-1.0f, time_to_beat());
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_stopped_until_locked);
    RUN_TEST(test_beat_spacing);
    RUN_TEST(test_lock_phase);
    RUN_TEST(test_lock_wraps_phase);
    RUN_TEST(test_phase_pushed_past_one);
    RUN_TEST(test_phase_pulled_below_zero);
    RUN_TEST(test_adjust_bpm);
    RUN_TEST(test_reset);
    return UNITY_END();
}
