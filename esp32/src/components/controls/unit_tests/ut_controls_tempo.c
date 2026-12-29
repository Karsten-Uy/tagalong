/*

Unit tests for controls_tempo.c. They run on a computer, not the board. From esp32/:

  make ut_controls_tempo

*/

#include "controls_tempo.h"
#include "unity.h"

#define STEP_MS 10   // how often the board reads its switches
#define NO_BEAT 0.0f // tracked_bpm when the tracker has no beat

static controls_tempo_t tempo;

// Unity runs this before each test, so every test starts as at power-on
void setUp(void)
{
    controls_tempo_init(&tempo);
}

void tearDown(void)
{
}

// Down at now_ms and up 100 ms later. Returns whether it set the tempo
static bool tap(uint32_t now_ms, float tracked_bpm)
{
    bool set = controls_tempo_tap(&tempo, now_ms, tracked_bpm);
    controls_tempo_check_hold(&tempo, now_ms + 100, tracked_bpm);
    controls_tempo_release(&tempo);
    return set;
}

// Down at now_ms, kept down for 3 s, then up
static void keep_down(uint32_t now_ms, float tracked_bpm)
{
    controls_tempo_tap(&tempo, now_ms, tracked_bpm);
    for (uint32_t t = 0; t <= 3000; t += STEP_MS) {
        controls_tempo_check_hold(&tempo, now_ms + t, tracked_bpm);
    }
    controls_tempo_release(&tempo);
}

/*
  Overview:        Nothing is set at power-on.
  In scope:        controls_tempo_init
  Out of scope:    Everything after it (the other tests)
  Stimulus:        A new tempo
  Pass conditions: Not held, starting at 120 bpm, no hint
*/
static void test_power_on(void)
{
    TEST_ASSERT_FALSE(tempo.held);
    TEST_ASSERT_EQUAL_FLOAT(120.0f, tempo.start_bpm);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, tempo.hint_bpm);
}

/*
  Overview:        Two or more taps set the tempo, and it stays held.
  In scope:        controls_tempo_tap and _release, with and without a tracked tempo
  Out of scope:    A tracked tempo near half or double (test_taps_correct_half_and_double)
  Stimulus:        2 to 8 taps, 600 ms apart. 8 is more than the history holds
  Pass conditions: The first tap returns false, all others true. Held at 100 bpm, also as
                   the hint, after the switch is released
*/
static void test_taps_set_the_tempo(void)
{
    const float tracked_bpm[] = {NO_BEAT, 104.0f};
    for (int k = 0; k < 2; k++) {
        controls_tempo_init(&tempo);
        for (uint32_t i = 0; i < 8; i++) {
            TEST_ASSERT_EQUAL(i > 0, tap(i * 600, tracked_bpm[k]));
            TEST_ASSERT_EQUAL(i > 0, tempo.held);
            if (i == 0) continue;
            TEST_ASSERT_FLOAT_WITHIN(0.01f, 100.0f, tempo.held_bpm);
            TEST_ASSERT_FLOAT_WITHIN(0.01f, 100.0f, tempo.hint_bpm);
        }
    }
}

/*
  Overview:        The tempo is the average of the last 5 taps.
  In scope:        Dropping the oldest tap
  Out of scope:    Steady taps (test_taps_set_the_tempo)
  Stimulus:        3 taps 1000 ms apart, then 4 more 500 ms apart
  Pass conditions: 96 bpm after the sixth tap, which still counts one slow gap. 120 bpm
                   after the seventh, when the last 5 taps are all 500 ms apart
*/
static void test_average_of_the_last_taps(void)
{
    const uint32_t times[] = {0, 1000, 2000, 2500, 3000, 3500, 4000};
    for (int i = 0; i < 6; i++) tap(times[i], NO_BEAT);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 96.0f, tempo.held_bpm); // 4 beats in 2500 ms
    tap(times[6], NO_BEAT);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 120.0f, tempo.held_bpm);
}

/*
  Overview:        A tap on its own changes nothing.
  In scope:        A single tap, also long after its release, and taps too far apart to
                   belong together
  Out of scope:    Keeping the switch down
  Stimulus:        Taps at 0, 1501 and 2001 ms, then one at 10 s. Also two taps exactly
                   1500 ms apart
  Pass conditions: Not held after the first two. The third makes it 120 bpm, and the last
                   one leaves it there. 1500 ms still belongs together: 40 bpm
*/
static void test_one_tap_does_nothing(void)
{
    TEST_ASSERT_FALSE(tap(0, 104.0f));
    controls_tempo_check_hold(&tempo, 1400, 104.0f); // up since 100 ms, so not a long press
    TEST_ASSERT_FALSE(tempo.held);
    TEST_ASSERT_FALSE(tap(1501, 104.0f));
    TEST_ASSERT_FALSE(tempo.held);

    TEST_ASSERT_TRUE(tap(2001, 104.0f));
    TEST_ASSERT_FALSE(tap(10000, 104.0f));
    TEST_ASSERT_TRUE(tempo.held);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 120.0f, tempo.held_bpm);

    controls_tempo_init(&tempo);
    tap(0, NO_BEAT);
    TEST_ASSERT_TRUE(tap(1500, NO_BEAT));
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 40.0f, tempo.held_bpm);
}

/*
  Overview:        A bounce does not count as a tap.
  In scope:        TAP_MIN_MS
  Out of scope:    The bounce filter in driver_control
  Stimulus:        Taps at 0, 600 and 1200 ms, with extra ones 20 and 199 ms after the first
  Pass conditions: The extra ones return false, and the tempo is 100 bpm
*/
static void test_bounce_is_ignored(void)
{
    tap(0, NO_BEAT);
    TEST_ASSERT_FALSE(tap(20, NO_BEAT));
    TEST_ASSERT_FALSE(tap(199, NO_BEAT));
    tap(600, NO_BEAT);
    tap(1200, NO_BEAT);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 100.0f, tempo.held_bpm);
}

/*
  Overview:        Taps near half or double the tracked tempo use the tracker's number.
  In scope:        controls_tempo_snap, and its 6% limit
  Out of scope:    Taps without a tracked tempo (test_taps_set_the_tempo)
  Stimulus:        Taps 594 ms apart (101.01 bpm) with several tracked tempos
  Pass conditions: Exactly 101.5 for 50.75 and 203. Close to neither, or close to the
                   tracked tempo itself: 101.01
*/
static void test_taps_correct_half_and_double(void)
{
    const float tracked_bpm[]  = {50.75f, 203.0f, 101.5f, 54.0f, 188.0f};
    const float expected_bpm[] = {101.5f, 101.5f, 101.01f, 101.01f, 101.01f};
    for (int k = 0; k < 5; k++) {
        controls_tempo_init(&tempo);
        tap(0, tracked_bpm[k]);
        tap(594, tracked_bpm[k]);
        TEST_ASSERT_FLOAT_WITHIN(0.01f, expected_bpm[k], tempo.held_bpm);
        TEST_ASSERT_FLOAT_WITHIN(0.01f, expected_bpm[k], tempo.hint_bpm);
    }
}

/*
  Overview:        Keeping the switch down holds the tempo, and again follows.
  In scope:        controls_tempo_check_hold, with and without a beat
  Out of scope:    How long is long enough (ut_controls_buttons.c)
  Stimulus:        Kept down for 3 s while following 104 bpm, then again. Then without a
                   beat, after the starting tempo was moved to 93
  Pass conditions: Held at 104, then not held, then held at 93. Never a hint, because the
                   player did not choose these tempos
*/
static void test_keeping_it_down_holds_and_follows(void)
{
    keep_down(0, 104.0f);
    TEST_ASSERT_TRUE(tempo.held);
    TEST_ASSERT_EQUAL_FLOAT(104.0f, tempo.held_bpm);

    keep_down(5000, 90.0f);
    TEST_ASSERT_FALSE(tempo.held);

    controls_tempo_update(&tempo, 93.0f);
    keep_down(10000, NO_BEAT);
    TEST_ASSERT_TRUE(tempo.held);
    TEST_ASSERT_EQUAL_FLOAT(93.0f, tempo.held_bpm);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, tempo.hint_bpm);
}

/*
  Overview:        Keeping the last tap down lets go of the tapped tempo.
  In scope:        A tap that becomes a long press, and the tap after it
  Out of scope:    A long press without taps (test_keeping_it_down_holds_and_follows)
  Stimulus:        Taps at 0 and 600 ms, and one at 1200 ms that is kept down until 2300 ms.
                   Then a tap at 2400 ms
  Pass conditions: Held after the taps, not after the long press. The later tap is the first
                   of a new count, so it does nothing
*/
static void test_keeping_the_last_tap_down_follows(void)
{
    tap(0, NO_BEAT);
    tap(600, NO_BEAT);
    controls_tempo_tap(&tempo, 1200, NO_BEAT);
    TEST_ASSERT_TRUE(tempo.held);
    for (uint32_t t = 1200; t <= 2300; t += STEP_MS) controls_tempo_check_hold(&tempo, t, NO_BEAT);
    TEST_ASSERT_FALSE(tempo.held);
    controls_tempo_release(&tempo);

    TEST_ASSERT_FALSE(tap(2400, NO_BEAT));
    TEST_ASSERT_FALSE(tempo.held);
}

/*
  Overview:        The BPM buttons go to the next whole number.
  In scope:        controls_tempo_nudge: held, following, and without a beat
  Out of scope:    Repeating while kept down (ut_controls_buttons.c)
  Stimulus:        + while following 99.86, then - with 90 tracked. Then + twice without a
                   beat, from power-on
  Pass conditions: Held at 101, then 100: once held, the tracked tempo no longer matters.
                   Without a beat it is not held, and starts at 122. Always also the hint
*/
static void test_nudge(void)
{
    controls_tempo_nudge(&tempo, 1, 99.86f);
    TEST_ASSERT_TRUE(tempo.held);
    TEST_ASSERT_EQUAL_FLOAT(101.0f, tempo.held_bpm);
    controls_tempo_nudge(&tempo, -1, 90.0f);
    TEST_ASSERT_EQUAL_FLOAT(100.0f, tempo.held_bpm);
    TEST_ASSERT_EQUAL_FLOAT(100.0f, tempo.hint_bpm);

    controls_tempo_init(&tempo);
    controls_tempo_nudge(&tempo, 1, NO_BEAT);
    controls_tempo_nudge(&tempo, 1, NO_BEAT);
    TEST_ASSERT_FALSE(tempo.held);
    TEST_ASSERT_EQUAL_FLOAT(122.0f, tempo.start_bpm);
    TEST_ASSERT_EQUAL_FLOAT(122.0f, tempo.hint_bpm);
}

/*
  Overview:        The BPM buttons stop at 40 and 300 bpm.
  In scope:        The limits in controls_tempo_nudge
  Out of scope:    Tempos in between (test_nudge)
  Stimulus:        + at 300 and - at 40
  Pass conditions: Still 300 and 40
*/
static void test_nudge_stops_at_the_limits(void)
{
    controls_tempo_nudge(&tempo, 1, 300.0f);
    TEST_ASSERT_EQUAL_FLOAT(300.0f, tempo.held_bpm);
    controls_tempo_init(&tempo);
    controls_tempo_nudge(&tempo, -1, 40.0f);
    TEST_ASSERT_EQUAL_FLOAT(40.0f, tempo.held_bpm);
}

/*
  Overview:        After a BPM button, the taps start a new count.
  In scope:        Forgetting the taps in controls_tempo_nudge
  Out of scope:    The new tempo (test_nudge)
  Stimulus:        A tap, then +, then a tap 600 ms after the first
  Pass conditions: The second tap does nothing, and the tempo is what + made it
*/
static void test_nudge_forgets_the_taps(void)
{
    tap(0, 90.0f);
    controls_tempo_nudge(&tempo, 1, 90.0f);
    TEST_ASSERT_FALSE(tap(600, 90.0f));
    TEST_ASSERT_EQUAL_FLOAT(91.0f, tempo.held_bpm);
}

/*
  Overview:        When the beat is lost, the last tempo carries on.
  In scope:        controls_tempo_update, while following, held, and with neither
  Out of scope:    The tempo of the effects, which beat_clock chooses
  Stimulus:        93 tracked, then no beat. Then held at 101 with 90 tracked
  Pass conditions: Starts at 93 both times, then at 101: the held tempo wins
*/
static void test_carries_on_when_the_beat_is_lost(void)
{
    controls_tempo_update(&tempo, 93.0f);
    TEST_ASSERT_EQUAL_FLOAT(93.0f, tempo.start_bpm);
    controls_tempo_update(&tempo, NO_BEAT);
    TEST_ASSERT_EQUAL_FLOAT(93.0f, tempo.start_bpm);
    TEST_ASSERT_FALSE(tempo.held);

    controls_tempo_nudge(&tempo, 1, 100.0f);
    controls_tempo_update(&tempo, 90.0f);
    TEST_ASSERT_EQUAL_FLOAT(101.0f, tempo.start_bpm);
}

/*
  Overview:        Listening again lets go of the tempo, but keeps the hint.
  In scope:        controls_tempo_listen_again, with and without a hint
  Out of scope:    Finding the new tempo, which the tracker does
  Stimulus:        Tapped at 150, let go, then followed 75 by mistake and held it. Then the
                   same call at 93 bpm without a hint
  Pass conditions: Not held, and starts at 150 again, which is still the hint. Without a
                   hint it still starts at 93
*/
static void test_listen_again(void)
{
    tap(0, NO_BEAT);
    tap(400, NO_BEAT);
    keep_down(5000, NO_BEAT);
    controls_tempo_update(&tempo, 75.0f);
    TEST_ASSERT_EQUAL_FLOAT(75.0f, tempo.start_bpm);
    keep_down(10000, 75.0f);
    TEST_ASSERT_TRUE(tempo.held);

    controls_tempo_listen_again(&tempo);
    TEST_ASSERT_FALSE(tempo.held);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 150.0f, tempo.hint_bpm);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 150.0f, tempo.start_bpm);

    controls_tempo_init(&tempo);
    controls_tempo_update(&tempo, 93.0f);
    controls_tempo_listen_again(&tempo);
    TEST_ASSERT_EQUAL_FLOAT(93.0f, tempo.start_bpm);
}

/*
  Overview:        Listening again also forgets the switch and the taps.
  In scope:        A press and a tap from before controls_tempo_listen_again
  Out of scope:    The tempo (test_listen_again)
  Stimulus:        A tap at 0 that is still down at the call, checked for 3 s. Then the same
                   call between two taps 500 ms apart
  Pass conditions: The press does not become a long one, and the second tap does nothing
*/
static void test_listen_again_cancels_the_press(void)
{
    controls_tempo_tap(&tempo, 0, 90.0f);
    controls_tempo_listen_again(&tempo);
    for (uint32_t t = 0; t <= 3000; t += STEP_MS) controls_tempo_check_hold(&tempo, t, 90.0f);
    TEST_ASSERT_FALSE(tempo.held);
    controls_tempo_release(&tempo);

    tap(5000, 90.0f);
    controls_tempo_listen_again(&tempo);
    TEST_ASSERT_FALSE(tap(5500, 90.0f));
    TEST_ASSERT_FALSE(tempo.held);
}

/*
  Overview:        Taps still work when the time wraps back to 0, after 49 days.
  In scope:        The time differences in controls_tempo_tap
  Out of scope:    The long press (ut_controls_buttons.c)
  Stimulus:        3 taps 600 ms apart, the first 300 ms before the wrap
  Pass conditions: 100 bpm
*/
static void test_time_wraps(void)
{
    uint32_t start = UINT32_MAX - 299; // 300 ms later it is 0
    for (uint32_t i = 0; i < 3; i++) tap(start + i * 600, NO_BEAT);
    TEST_ASSERT_TRUE(tempo.held);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 100.0f, tempo.held_bpm);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_power_on);
    RUN_TEST(test_taps_set_the_tempo);
    RUN_TEST(test_average_of_the_last_taps);
    RUN_TEST(test_one_tap_does_nothing);
    RUN_TEST(test_bounce_is_ignored);
    RUN_TEST(test_taps_correct_half_and_double);
    RUN_TEST(test_keeping_it_down_holds_and_follows);
    RUN_TEST(test_keeping_the_last_tap_down_follows);
    RUN_TEST(test_nudge);
    RUN_TEST(test_nudge_stops_at_the_limits);
    RUN_TEST(test_nudge_forgets_the_taps);
    RUN_TEST(test_carries_on_when_the_beat_is_lost);
    RUN_TEST(test_listen_again);
    RUN_TEST(test_listen_again_cancels_the_press);
    RUN_TEST(test_time_wraps);
    return UNITY_END();
}
