/*

Unit tests for controls_buttons.c. They run on a computer, not the board. From esp32/:

  make ut_controls_buttons

*/

#include "controls_buttons.h"
#include "unity.h"

#define STEP_MS 10 // how often the board reads its switches

static controls_hold_t   hold;
static controls_repeat_t repeat;

// Unity runs this before each test, so every test starts with both up
void setUp(void)
{
    hold   = (controls_hold_t){0};
    repeat = (controls_repeat_t){0};
}

void tearDown(void)
{
}

/*
  Overview:        A quick press is a short one, and is over once it is released.
  In scope:        controls_hold_press, _release and _check
  Out of scope:    Bouncing, which driver_control removes
  Stimulus:        Down at 0, checked every 10 ms, up at 990 ms, then checked for 5 s more
  Pass conditions: Never a long press, not even after the release. The release returns true
*/
static void test_short_press(void)
{
    controls_hold_press(&hold, 0);
    for (uint32_t t = STEP_MS; t <= 990; t += STEP_MS) {
        TEST_ASSERT_FALSE(controls_hold_check(&hold, t));
    }
    TEST_ASSERT_TRUE(controls_hold_release(&hold));
    for (uint32_t t = 1000; t <= 6000; t += STEP_MS) {
        TEST_ASSERT_FALSE(controls_hold_check(&hold, t));
    }
}

/*
  Overview:        A long press acts once, on time, and is not also a short one.
  In scope:        controls_hold_check, and controls_hold_release after it
  Out of scope:    A press that starts while already down
  Stimulus:        Down at 0, checked every 10 ms for 3 s, then up
  Pass conditions: True once, at 1000 ms. The release returns false
*/
static void test_long_press(void)
{
    controls_hold_press(&hold, 0);
    for (uint32_t t = STEP_MS; t <= 3000; t += STEP_MS) {
        TEST_ASSERT_EQUAL_MESSAGE(t == 1000, controls_hold_check(&hold, t), "acted at the wrong time");
    }
    TEST_ASSERT_FALSE(controls_hold_release(&hold));
}

/*
  Overview:        Each press starts from nothing.
  In scope:        Using the switch again after a long and after a short press
  Out of scope:    The timing of a single press (test_long_press)
  Stimulus:        A long press, a short one at 5 s, then a long one at 6 s
  Pass conditions: Each gives its own answer, and the last one is timed from 6 s
*/
static void test_hold_can_be_used_again(void)
{
    controls_hold_press(&hold, 0);
    TEST_ASSERT_TRUE(controls_hold_check(&hold, 1000));
    TEST_ASSERT_FALSE(controls_hold_release(&hold));

    controls_hold_press(&hold, 5000);
    TEST_ASSERT_FALSE(controls_hold_check(&hold, 5200));
    TEST_ASSERT_TRUE(controls_hold_release(&hold));

    controls_hold_press(&hold, 6000);
    TEST_ASSERT_FALSE(controls_hold_check(&hold, 6990));
    TEST_ASSERT_TRUE(controls_hold_check(&hold, 7000));
}

/*
  Overview:        A cancelled press does nothing, and the next one works again.
  In scope:        controls_hold_cancel, during a press and without one
  Out of scope:    Why a press is cancelled
  Stimulus:        Down at 0, cancelled at 300 ms, kept down for 2 s, then up. Then a short press,
                   with a cancel before it
  Pass conditions: The first press is not long and not short. The second one is short
*/
static void test_cancel(void)
{
    controls_hold_press(&hold, 0);
    TEST_ASSERT_FALSE(controls_hold_check(&hold, 300));
    controls_hold_cancel(&hold);
    for (uint32_t t = 310; t <= 2000; t += STEP_MS) {
        TEST_ASSERT_FALSE(controls_hold_check(&hold, t));
    }
    TEST_ASSERT_FALSE(controls_hold_release(&hold));

    controls_hold_cancel(&hold);
    controls_hold_press(&hold, 3000);
    TEST_ASSERT_TRUE(controls_hold_release(&hold));
}

/*
  Overview:        Nothing happens when nothing was pressed.
  In scope:        Structs that are all zeros, at a time long after 0
  Out of scope:    After a press (the other tests)
  Stimulus:        Checks and releases from 10 s on, without a press
  Pass conditions: False every time
*/
static void test_nothing_without_a_press(void)
{
    TEST_ASSERT_FALSE(controls_hold_check(&hold, 10000));
    TEST_ASSERT_FALSE(controls_hold_release(&hold));
    TEST_ASSERT_FALSE(controls_repeat_check(&repeat, 10000));
    controls_repeat_release(&repeat);
    TEST_ASSERT_FALSE(controls_repeat_check(&repeat, 20000));
}

/*
  Overview:        A button that is kept down repeats, until it is released.
  In scope:        controls_repeat_press, _release and _check
  Out of scope:    The press itself, which is not a repeat
  Stimulus:        Down at 0, checked every 10 ms until 950 ms, then up
  Pass conditions: True at 500, 600, 700, 800 and 900 ms only, and never after the release
*/
static void test_repeat(void)
{
    controls_repeat_press(&repeat, 0);
    for (uint32_t t = STEP_MS; t <= 950; t += STEP_MS) {
        bool expected = t >= 500 && t % 100 == 0;
        TEST_ASSERT_EQUAL_MESSAGE(expected, controls_repeat_check(&repeat, t), "acted at the wrong time");
    }
    controls_repeat_release(&repeat);
    for (uint32_t t = 960; t <= 3000; t += STEP_MS) {
        TEST_ASSERT_FALSE(controls_repeat_check(&repeat, t));
    }
}

/*
  Overview:        Checks that come late do not slow the repeats down.
  In scope:        Counting from when a repeat was due, not from when it was noticed
  Out of scope:    Checks more than one repeat late
  Stimulus:        Down at 0, checked every 70 ms until 9940 ms
  Pass conditions: 95 repeats, one for each 100 ms from 500 to 9900. Counting from the late
                   checks would give 68
*/
static void test_late_checks_do_not_slow_repeats(void)
{
    int repeats = 0;
    controls_repeat_press(&repeat, 0);
    for (uint32_t t = 70; t <= 9940; t += 70) {
        repeats += controls_repeat_check(&repeat, t);
    }
    TEST_ASSERT_EQUAL(95, repeats);
}

/*
  Overview:        Nothing goes wrong when the time wraps back to 0, after 49 days.
  In scope:        The time comparisons in both _check functions
  Out of scope:    Presses longer than 24 days
  Stimulus:        Both pressed 300 ms before the wrap, checked every 10 ms for 1 s
  Pass conditions: The long press comes after exactly 1000 ms. The repeats come after 500,
                   600, 700, 800, 900 and 1000 ms
*/
static void test_time_wraps(void)
{
    uint32_t start = UINT32_MAX - 299; // 300 ms later it is 0
    controls_hold_press(&hold, start);
    controls_repeat_press(&repeat, start);
    for (uint32_t t = STEP_MS; t <= 1000; t += STEP_MS) {
        bool expected = t >= 500 && t % 100 == 0;
        TEST_ASSERT_EQUAL_MESSAGE(t == 1000, controls_hold_check(&hold, start + t), "long press");
        TEST_ASSERT_EQUAL_MESSAGE(expected, controls_repeat_check(&repeat, start + t), "repeat");
    }
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_short_press);
    RUN_TEST(test_long_press);
    RUN_TEST(test_hold_can_be_used_again);
    RUN_TEST(test_cancel);
    RUN_TEST(test_nothing_without_a_press);
    RUN_TEST(test_repeat);
    RUN_TEST(test_late_checks_do_not_slow_repeats);
    RUN_TEST(test_time_wraps);
    return UNITY_END();
}
