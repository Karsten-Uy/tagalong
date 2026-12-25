/*

Unit tests for tracker_enable_fsm.c. They run on a computer, not the board.
From esp32/:

  make ut_tracker_enable_fsm

*/

#include "tracker_enable_fsm_priv.h"
#include "unity.h"
#include <math.h>

// Round numbers, not the tuned ones: 4 updates of warm-up, 2 of cooldown
static const tracker_enable_fsm_config_t config = {
    .on_level = 20.0f,
    .off_frac = 0.01f,
    .level_tau_sec = 10.0f,
    .warmup_sec = 2.0f,
    .cooldown_sec = 1.0f,
    .update_sec = 0.5f,
};

static tracker_enable_fsm_t fsm;

// Unity runs this before each test, so every test starts silent
void setUp(void)
{
    tracker_enable_fsm_init(&fsm, &config);
}

void tearDown(void) {}

// Returns the state after the last update
static tracker_fsm_state_t feed(float energy, int updates)
{
    for (int k = 0; k < updates; k++) tracker_enable_fsm_process(&fsm, energy);
    return fsm.state;
}

static void start_playing(float energy)
{
    TEST_ASSERT_EQUAL(TRACKER_PLAYING, feed(energy, 5));
}

/*
  Overview:        Quiet noise never starts the tracker.
  In scope:        The start state, and energy up to on_level
  Out of scope:    Energy above on_level (test_warmup_then_playing)
  Stimulus:        100 updates at exactly on_level
  Pass conditions: SILENT before and after
*/
static void test_noise_stays_silent(void)
{
    TEST_ASSERT_EQUAL(TRACKER_SILENT, fsm.state);
    TEST_ASSERT_EQUAL(TRACKER_SILENT, feed(20.0f, 100));
}

/*
  Overview:        Steady playing opens the gate after the warm-up time.
  In scope:        SILENT to WARMUP to PLAYING, and the warm-up timing
  Out of scope:    Playing that stops during the warm-up (test_short_burst_ignored)
  Stimulus:        Energy 100: 1 update, then 3 more, then 1 more
  Pass conditions: WARMUP, still WARMUP, then PLAYING
*/
static void test_warmup_then_playing(void)
{
    TEST_ASSERT_EQUAL(TRACKER_WARMUP, feed(100.0f, 1));
    TEST_ASSERT_EQUAL(TRACKER_WARMUP, feed(100.0f, 3));
    TEST_ASSERT_EQUAL(TRACKER_PLAYING, feed(100.0f, 1));
}

/*
  Overview:        A short burst, such as a bumped guitar, does not open the gate.
  In scope:        WARMUP back to SILENT, and the warm-up starting over
  Out of scope:    Stopping after PLAYING (test_stop_goes_silent)
  Stimulus:        4 updates of energy 100, 1 of 0, then 4 more of 100
  Pass conditions: SILENT after the gap, and still only WARMUP at the end
*/
static void test_short_burst_ignored(void)
{
    feed(100.0f, 4);
    TEST_ASSERT_EQUAL(TRACKER_SILENT, feed(0.0f, 1));
    TEST_ASSERT_EQUAL(TRACKER_WARMUP, feed(100.0f, 4));
}

/*
  Overview:        Stopping closes the gate after the cooldown time.
  In scope:        PLAYING to COOLDOWN to SILENT, and the cooldown timing
  Out of scope:    Playing again during the cooldown (test_short_gap_keeps_playing)
  Stimulus:        Playing at energy 1000, then 3 updates of 0
  Pass conditions: COOLDOWN, COOLDOWN, SILENT
*/
static void test_stop_goes_silent(void)
{
    start_playing(1000.0f);
    TEST_ASSERT_EQUAL(TRACKER_COOLDOWN, feed(0.0f, 1));
    TEST_ASSERT_EQUAL(TRACKER_COOLDOWN, feed(0.0f, 1));
    TEST_ASSERT_EQUAL(TRACKER_SILENT, feed(0.0f, 1));
}

/*
  Overview:        A short gap in the playing does not close the gate.
  In scope:        COOLDOWN back to PLAYING, the cooldown starting over, and
                   the playing level staying frozen during the gap
  Out of scope:    Gaps longer than the cooldown (test_stop_goes_silent)
  Stimulus:        Playing at 1000, 2 updates of 0, 1 of 1000, 2 of 0
  Pass conditions: PLAYING after the first gap with the level still 1000, and
                   COOLDOWN, not SILENT, at the end
*/
static void test_short_gap_keeps_playing(void)
{
    start_playing(1000.0f);
    feed(0.0f, 2);
    TEST_ASSERT_EQUAL_FLOAT(1000.0f, fsm.play_level);
    TEST_ASSERT_EQUAL(TRACKER_PLAYING, feed(1000.0f, 1));
    TEST_ASSERT_EQUAL(TRACKER_COOLDOWN, feed(0.0f, 2));
}

/*
  Overview:        "Stopped" depends on how loud the playing was.
  In scope:        The stop level, off_frac times the playing level
  Out of scope:    The playing level changing over time (test_level_falls_slowly)
  Stimulus:        Energy 5 after playing at 1000, then 5 after playing at 100
  Pass conditions: COOLDOWN after 1000 (stop level 10: strings ringing), but
                   PLAYING after 100 (stop level 1: quiet playing)
*/
static void test_stop_level_follows_loudness(void)
{
    start_playing(1000.0f);
    TEST_ASSERT_EQUAL(TRACKER_COOLDOWN, feed(5.0f, 1));

    setUp();
    start_playing(100.0f);
    TEST_ASSERT_EQUAL(TRACKER_PLAYING, feed(5.0f, 1));
}

/*
  Overview:        The playing level jumps up at once and falls slowly.
  In scope:        play_level while PLAYING
  Out of scope:    play_level during COOLDOWN (test_short_gap_keeps_playing)
  Stimulus:        Playing at 1000, 1 update at 5000, then 10 s (one tau) at 1000
  Pass conditions: 5000 at once, then 1000 + 4000 / e = 2471.5 within 1
*/
static void test_level_falls_slowly(void)
{
    start_playing(1000.0f);
    feed(5000.0f, 1);
    TEST_ASSERT_EQUAL_FLOAT(5000.0f, fsm.play_level);
    feed(1000.0f, 20);
    TEST_ASSERT_FLOAT_WITHIN(1.0f, 1000.0f + 4000.0f * expf(-1.0f), fsm.play_level);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_noise_stays_silent);
    RUN_TEST(test_warmup_then_playing);
    RUN_TEST(test_short_burst_ignored);
    RUN_TEST(test_stop_goes_silent);
    RUN_TEST(test_short_gap_keeps_playing);
    RUN_TEST(test_stop_level_follows_loudness);
    RUN_TEST(test_level_falls_slowly);
    return UNITY_END();
}
