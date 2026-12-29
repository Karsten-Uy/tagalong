/*

Unit tests for controls_status.c. They run on a computer, not the board. From esp32/:

  make ut_controls_status

*/

#include "controls_status.h"
#include "unity.h"
#include <math.h>
#include <string.h>

static controls_peak_hold_t    hold;
static controls_settled_t      settled;
static controls_drift_lights_t lights;
static uint32_t                now_ms;

void setUp(void)
{
    memset(&hold, 0, sizeof(hold));
    memset(&settled, 0, sizeof(settled));
    memset(&lights, 0, sizeof(lights));
    now_ms = 0;
}

void tearDown(void)
{
}

// Plays one tempo for a while, with a call every 10 ms. Returns the last settled tempo
static float play(float bpm, uint32_t duration_ms)
{
    float result = 0.0f;
    for (uint32_t i = 0; i < duration_ms / 10; i++) {
        result = controls_settled_update(&settled, now_ms, bpm);
        now_ms += 10;
    }
    return result;
}

/*
  Overview:        The input level is the loudest peak, not the last one.
  In scope:        controls_peak_hold_update, within one value and across values
  Out of scope:    When a peak is forgotten (test_peak_is_forgotten)
  Stimulus:        A loud peak between quiet ones, all within 100 ms. Then a quiet one in the next
                   value, and a louder one after it. Then one peak on its own, at each place in the
                   history
  Pass conditions: In percent and rounded, and it only goes up. A peak is kept wherever it is stored
*/
static void test_peak_keeps_the_loudest(void)
{
    TEST_ASSERT_EQUAL(0, controls_peak_hold_update(&hold, 0, 0.0f));
    TEST_ASSERT_EQUAL(20, controls_peak_hold_update(&hold, 6, 0.2f));
    TEST_ASSERT_EQUAL(70, controls_peak_hold_update(&hold, 12, 0.699f)); // rounds up
    TEST_ASSERT_EQUAL(70, controls_peak_hold_update(&hold, 18, 0.1f));
    TEST_ASSERT_EQUAL(70, controls_peak_hold_update(&hold, 150, 0.1f));
    TEST_ASSERT_EQUAL(100, controls_peak_hold_update(&hold, 250, 1.0f));

    for (uint32_t k = 0; k < CONTROLS_PEAK_COUNT; k++) {
        memset(&hold, 0, sizeof(hold));
        controls_peak_hold_update(&hold, 100 * k, 0.9f);
        TEST_ASSERT_EQUAL(90, controls_peak_hold_update(&hold, 100 * k + 100, 0.1f));
    }
}

/*
  Overview:        A peak shows for about 2 seconds, then the next loudest one does.
  In scope:        How long controls_peak_hold_update holds a peak
  Out of scope:    Calls that come late (test_peak_after_a_late_call)
  Stimulus:        0.9 at the start and 0.5 one second later, then silence, a call every 10 ms.
                   Once from time 0, and once with a clock that wraps around in between
  Pass conditions: 90 until just before 2 s, 50 from then until just before 3 s, then 0
*/
static void test_peak_is_forgotten(void)
{
    const uint32_t starts[] = {0, UINT32_MAX - 1499};
    for (int k = 0; k < 2; k++) {
        memset(&hold, 0, sizeof(hold));
        hold.started_ms = starts[k];
        for (uint32_t ms = 0; ms < 3500; ms += 10) {
            float peak     = ms == 0 ? 0.9f : ms == 1000 ? 0.5f : 0.0f;
            int   expected = ms < 2000 ? 90 : ms < 3000 ? 50 : 0;
            TEST_ASSERT_EQUAL(expected, controls_peak_hold_update(&hold, starts[k] + ms, peak));
        }
    }
}

/*
  Overview:        A late call forgets what is too old, and does not shift the times after it.
  In scope:        controls_peak_hold_update moving on by several values in one call
  Out of scope:    Regular calls (test_peak_is_forgotten)
  Stimulus:        A peak at 0 and one at 1050 ms, with no calls in between. The next calls are just
                   before and at 2 s, then just before and at 3 s. Then a new peak, and a call 10 s
                   later
  Pass conditions: The first is gone at 2 s and the second at 3 s: its value began at 1000 ms, not
                   at the late call. After the 10 s only the last peak is left
*/
static void test_peak_after_a_late_call(void)
{
    TEST_ASSERT_EQUAL(90, controls_peak_hold_update(&hold, 0, 0.9f));
    TEST_ASSERT_EQUAL(90, controls_peak_hold_update(&hold, 1050, 0.5f));
    TEST_ASSERT_EQUAL(90, controls_peak_hold_update(&hold, 1990, 0.0f));
    TEST_ASSERT_EQUAL(50, controls_peak_hold_update(&hold, 2000, 0.0f));
    TEST_ASSERT_EQUAL(50, controls_peak_hold_update(&hold, 2990, 0.0f));
    TEST_ASSERT_EQUAL(0, controls_peak_hold_update(&hold, 3000, 0.0f));

    TEST_ASSERT_EQUAL(80, controls_peak_hold_update(&hold, 3010, 0.8f));
    TEST_ASSERT_EQUAL(10, controls_peak_hold_update(&hold, 13010, 0.1f));
}

/*
  Overview:        The settled tempo starts at once, and moves after 8 steady seconds at another.
  In scope:        controls_settled_update with a small change of tempo
  Out of scope:    Big changes (test_settled_starts_again), unsteady playing
                   (test_settled_ignores_unsteady_playing)
  Stimulus:        100 BPM for 10 s, then 103 BPM. Once from time 0, and once with a clock that
                   wraps around in between
  Pass conditions: 100 from the first call. Still 100 just before 8 s of 103, and 103 just after
*/
static void test_settled_moves_once_steady(void)
{
    const uint32_t starts[] = {0, UINT32_MAX - 11999};
    for (int k = 0; k < 2; k++) {
        memset(&settled, 0, sizeof(settled));
        now_ms = starts[k];
        TEST_ASSERT_EQUAL_FLOAT(100.0f, play(100.0f, 10));
        TEST_ASSERT_EQUAL_FLOAT(100.0f, play(100.0f, 9990));
        TEST_ASSERT_EQUAL_FLOAT(100.0f, play(103.0f, 7900));
        TEST_ASSERT_EQUAL_FLOAT(103.0f, play(103.0f, 200));
    }
}

/*
  Overview:        The very first history needs its full 8 seconds, but not more.
  In scope:        When controls_settled_update first compares its history
  Out of scope:    A history that is already full (test_settled_moves_once_steady)
  Stimulus:        One call at 100 BPM, then 100.4 BPM: within the steady range, but not the same.
                   A call every 10 ms, starting at time 0
  Pass conditions: 100 until just before 8 s, and 100.4 at exactly 8 s
*/
static void test_settled_first_history(void)
{
    play(100.0f, 10);
    TEST_ASSERT_EQUAL_FLOAT(100.0f, play(100.4f, 7990)); // the last call is at 7990 ms
    TEST_ASSERT_EQUAL_FLOAT(100.4f, play(100.4f, 10));   // at 8000 ms
}

/*
  Overview:        Unsteady playing never becomes the settled tempo.
  In scope:        The steady range of controls_settled_update
  Out of scope:    Steady playing (test_settled_moves_once_steady)
  Stimulus:        After 10 s of 100 BPM, a slow slide up to 111 BPM in 32 s. Then from zeros, 10 s
                   of 100 BPM, 20 s of 103 and 104 BPM taking turns, and 10 s of 103 and 103.4
  Pass conditions: The slide moves it by no more than the steady range, 0.5 BPM, and is never taken
                   for a new song. 103 and 104 do not move it at all. The last two
                   are close enough together, so it moves there
*/
static void test_settled_ignores_unsteady_playing(void)
{
    play(100.0f, 10000);
    for (int i = 1; i <= 320; i++) {
        TEST_ASSERT_FLOAT_WITHIN(0.5f, 100.0f, play(100.0f + 0.035f * (float)i, 100));
    }

    memset(&settled, 0, sizeof(settled));
    play(100.0f, 10000);
    for (int i = 0; i < 20; i++) {
        TEST_ASSERT_EQUAL_FLOAT(100.0f, play(i % 2 ? 104.0f : 103.0f, 1000));
    }
    for (int i = 0; i < 10; i++) {
        play(i % 2 ? 103.4f : 103.0f, 1000);
    }
    TEST_ASSERT_FLOAT_WITHIN(0.21f, 103.2f, settled.bpm);
}

/*
  Overview:        A sudden big change is a new song, faster or slower.
  In scope:        controls_settled_update starting again
  Out of scope:    Small changes (test_settled_moves_once_steady)
  Stimulus:        100 BPM for 10 s, 120 for 5 s, then 100 again. Then 100.4 BPM, which is within
                   the steady range. Then double that. Then from zeros: 100 BPM for 10 s, one call
                   at 120, one at 100, and 100.4 for 1 s
  Pass conditions: The new tempo at once, both ways. The history starts again too: 100.4 has to wait
                   until it is full, also when the other song was only one call long. Counting double
                   is not a new song, so the tempo stays
*/
static void test_settled_starts_again(void)
{
    play(100.0f, 10000);
    TEST_ASSERT_EQUAL_FLOAT(120.0f, play(120.0f, 10));
    TEST_ASSERT_EQUAL_FLOAT(120.0f, play(120.0f, 4990));
    TEST_ASSERT_EQUAL_FLOAT(100.0f, play(100.0f, 10));

    TEST_ASSERT_EQUAL_FLOAT(100.0f, play(100.4f, 7900));
    TEST_ASSERT_EQUAL_FLOAT(100.4f, play(100.4f, 200));

    TEST_ASSERT_EQUAL_FLOAT(100.4f, play(200.8f, 1000));

    memset(&settled, 0, sizeof(settled));
    now_ms = 0;
    play(100.0f, 10010); // the next two calls come too soon after this to be stored
    play(120.0f, 10);
    play(100.0f, 10);
    TEST_ASSERT_EQUAL_FLOAT(100.0f, play(100.4f, 1000));
}

/*
  Overview:        Drift is how much faster the playing is, whichever way the beat is counted.
  In scope:        controls_drift
  Out of scope:    The lights
  Stimulus:        The same tempo, 4% faster and 4% slower, each also at half and double time
  Pass conditions: 0, 0.04 and -0.04, also at half and double time
*/
static void test_drift(void)
{
    const float counted[] = {0.5f, 1.0f, 2.0f};
    for (int k = 0; k < 3; k++) {
        TEST_ASSERT_FLOAT_WITHIN(1e-5f, 0.0f, controls_drift(100.0f * counted[k], 100.0f));
        TEST_ASSERT_FLOAT_WITHIN(1e-5f, 0.04f, controls_drift(104.0f * counted[k], 100.0f));
        TEST_ASSERT_FLOAT_WITHIN(1e-5f, -0.04f, controls_drift(96.0f * counted[k], 100.0f));
    }
}

/*
  Overview:        The lights show the side of the drift, and do not flicker near a limit.
  In scope:        controls_drift_lights_update with a valid drift
  Out of scope:    An unsure drift (test_drift_lights_off_when_unsure)
  Stimulus:        A drift that grows, shrinks and changes side, and the same mirrored
  Pass conditions: On from 0.6%, off below 0.4%, and no change in between. A small drift to the
                   other side turns it off, and a big one switches sides at once
*/
static void test_drift_lights(void)
{
    const float drifts[]   = {0.0f,  0.005f,  0.0065f, 0.005f, 0.0035f,
                              0.005f, 0.02f, -0.005f,  0.02f,  -0.02f};
    const int   expected[] = {0, 0, 1, 1, 0, 0, 1, 0, 1, -1};
    for (int side = -1; side <= 1; side += 2) {
        lights.side = 0;
        for (int k = 0; k < 10; k++) {
            int result = controls_drift_lights_update(&lights, true, (float)side * drifts[k]);
            TEST_ASSERT_EQUAL(side * expected[k], result);
            TEST_ASSERT_EQUAL(result, lights.side);
        }
    }
}

/*
  Overview:        Both lights are off when it is unsure how the playing compares.
  In scope:        controls_drift_lights_update when not valid
  Out of scope:    A valid drift (test_drift_lights)
  Stimulus:        Each light on, then not valid with a drift that would keep it on. Then valid
                   again with a drift between the two limits
  Pass conditions: Off at once, and it stays off after
*/
static void test_drift_lights_off_when_unsure(void)
{
    for (int side = -1; side <= 1; side += 2) {
        TEST_ASSERT_EQUAL(side, controls_drift_lights_update(&lights, true, (float)side * 0.02f));
        TEST_ASSERT_EQUAL(0, controls_drift_lights_update(&lights, false, (float)side * 0.02f));
        TEST_ASSERT_EQUAL(0, controls_drift_lights_update(&lights, true, (float)side * 0.005f));
    }
}

/*
  Overview:        The beat light flashes on the beat and fades, equally fast at every tempo.
  In scope:        controls_beat_light
  Out of scope:    Where the phase comes from
  Stimulus:        On the beat, 0.08 s after it at 60 and 120 BPM, halfway, and just before the
                   next one. Then not sure, and not running
  Pass conditions: 1 on the beat, and 1/e after 0.08 s. Dark halfway and just before the beat, also
                   when that phase is just below 0. 0.35 times as bright when not sure. Always 0
                   when not running
*/
static void test_beat_light(void)
{
    TEST_ASSERT_EQUAL_FLOAT(1.0f, controls_beat_light(true, true, 0.0f, 100.0f));
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, 0.3679f, controls_beat_light(true, true, 0.08f, 60.0f));
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, 0.3679f, controls_beat_light(true, true, 0.16f, 120.0f));
    TEST_ASSERT_TRUE(controls_beat_light(true, true, 0.5f, 100.0f) < 0.1f);
    TEST_ASSERT_TRUE(controls_beat_light(true, true, 0.99f, 100.0f) < 0.01f);
    TEST_ASSERT_TRUE(controls_beat_light(true, true, -0.01f, 100.0f) < 0.01f);

    TEST_ASSERT_EQUAL_FLOAT(0.35f, controls_beat_light(true, false, 0.0f, 100.0f));
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, 0.1288f, controls_beat_light(true, false, 0.08f, 60.0f));

    TEST_ASSERT_EQUAL_FLOAT(0.0f, controls_beat_light(false, true, 0.0f, 100.0f));
    TEST_ASSERT_EQUAL_FLOAT(0.0f, controls_beat_light(false, false, 0.0f, 100.0f));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_peak_keeps_the_loudest);
    RUN_TEST(test_peak_is_forgotten);
    RUN_TEST(test_peak_after_a_late_call);
    RUN_TEST(test_settled_moves_once_steady);
    RUN_TEST(test_settled_first_history);
    RUN_TEST(test_settled_ignores_unsteady_playing);
    RUN_TEST(test_settled_starts_again);
    RUN_TEST(test_drift);
    RUN_TEST(test_drift_lights);
    RUN_TEST(test_drift_lights_off_when_unsure);
    RUN_TEST(test_beat_light);
    return UNITY_END();
}
