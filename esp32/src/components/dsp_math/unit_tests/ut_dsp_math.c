/*

Unit tests for dsp_math.h. They run on a computer, not the board.
From esp32/:

  make ut_dsp_math

*/

#include "dsp_math.h"
#include "unity.h"

void setUp(void) {}

void tearDown(void) {}

/*
  Overview:        A value is limited to a range, and left alone inside it.
  In scope:        Below, above, inside and exactly on both ends
  Out of scope:    A low end above the high end, which makes no sense
  Stimulus:        Values around the range -1 to 3
  Pass conditions: The nearest value in the range, exactly
*/
static void test_clamp(void)
{
    const float values[]   = {-5.0f, -1.0f, 0.25f, 3.0f, 9.0f};
    const float expected[] = {-1.0f, -1.0f, 0.25f, 3.0f, 3.0f};
    for (int i = 0; i < 5; i++) {
        TEST_ASSERT_TRUE(dsp_clamp(values[i], -1.0f, 3.0f) == expected[i]);
    }
}

/*
  Overview:        The Hann window has the right shape.
  In scope:        Its start, quarter points and middle, and dividing by the length
  Out of scope:    Its effect on a spectrum (ut_novelty.c)
  Stimulus:        A window of 8
  Pass conditions: 0, 0.1464, 0.5, 0.8536, 1, and the same back down, within 1e-6
*/
static void test_hann_shape(void)
{
    const float expected[8] = {0.0f, 0.1464466f, 0.5f, 0.8535534f, 1.0f, 0.8535534f, 0.5f, 0.1464466f};
    float window[8];
    dsp_hann(window, 8);
    for (int i = 0; i < 8; i++) TEST_ASSERT_FLOAT_WITHIN(1e-6f, expected[i], window[i]);
}

/*
  Overview:        Any phase ends up from 0 to 1, at the same point of the cycle.
  In scope:        Phases above 1, below 0 and already in range
  Out of scope:    Very small negative phases (test_wrap_phase_never_one)
  Stimulus:        0.25 plus -3 to 3 whole cycles, and whole cycles alone
  Pass conditions: 0.25 every time, and 0 for the whole cycles
*/
static void test_wrap_phase(void)
{
    for (int cycles = -3; cycles <= 3; cycles++) {
        TEST_ASSERT_EQUAL_FLOAT(0.25f, dsp_wrap_phase(0.25f + (float)cycles));
        TEST_ASSERT_TRUE(dsp_wrap_phase((float)cycles) == 0.0f);
    }
}

/*
  Overview:        The result is never exactly 1, which would be a beat too many.
  In scope:        Rounding of phases just below 0
  Out of scope:    Normal phases (test_wrap_phase)
  Stimulus:        -1e-9, which plus 1 rounds to exactly 1 in a float
  Pass conditions: 0
*/
static void test_wrap_phase_never_one(void)
{
    TEST_ASSERT_TRUE(dsp_wrap_phase(-1e-9f) == 0.0f);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_clamp);
    RUN_TEST(test_hann_shape);
    RUN_TEST(test_wrap_phase);
    RUN_TEST(test_wrap_phase_never_one);
    return UNITY_END();
}
