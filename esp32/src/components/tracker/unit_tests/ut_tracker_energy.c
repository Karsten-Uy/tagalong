/*

Unit tests for tracker_energy.c. They run on a computer, not the board. From esp32/:

  make ut_tracker_energy

*/

#include "tracker_energy_priv.h"
#include "unity.h"

static tracker_energy_t energy;

// Unity runs this before each test. A window of 4 keeps the sums easy to check
void setUp(void)
{
    tracker_energy_init(&energy, 4);
}

void tearDown(void) {}

static void feed(float novelty, int frames)
{
    for (int k = 0; k < frames; k++) tracker_energy_process(&energy, novelty);
}

/*
  Overview:        The energy is the sum of the squares in the window.
  In scope:        process and get, before and when the window is full
  Out of scope:    Frames leaving the window (test_old_frames_drop_out)
  Stimulus:        Nothing, then novelty 1, 2, 3, 4
  Pass conditions: 0, then 1 after one frame, then 1 + 4 + 9 + 16 = 30
*/
static void test_sum_of_squares(void)
{
    TEST_ASSERT_EQUAL_FLOAT(0.0f, tracker_energy_get(&energy));
    feed(1.0f, 1);
    TEST_ASSERT_EQUAL_FLOAT(1.0f, tracker_energy_get(&energy));
    feed(2.0f, 1);
    feed(3.0f, 1);
    feed(4.0f, 1);
    TEST_ASSERT_EQUAL_FLOAT(30.0f, tracker_energy_get(&energy));
}

/*
  Overview:        Only the newest frames count, oldest out first.
  In scope:        The ring buffer wrapping round
  Out of scope:    Windows of other lengths
  Stimulus:        Novelty 1, 2, 3, 4, then 5
  Pass conditions: 4 + 9 + 16 + 25 = 54
*/
static void test_old_frames_drop_out(void)
{
    for (int k = 1; k <= 5; k++) feed((float)k, 1);
    TEST_ASSERT_EQUAL_FLOAT(54.0f, tracker_energy_get(&energy));
}

/*
  Overview:        Loud playing leaves nothing behind once it is over.
  In scope:        Rounding errors building up over a long run
  Out of scope:    Novelty too large for a float
  Stimulus:        10 minutes of uneven loud novelty, then 4 silent frames
  Pass conditions: Exactly 0
*/
static void test_no_drift(void)
{
    for (int k = 0; k < 103000; k++) feed(0.1f + 7.3f * (float)(k % 13), 1);
    feed(0.0f, 4);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, tracker_energy_get(&energy));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_sum_of_squares);
    RUN_TEST(test_old_frames_drop_out);
    RUN_TEST(test_no_drift);
    return UNITY_END();
}
