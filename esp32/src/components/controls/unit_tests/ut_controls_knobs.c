/*

Unit tests for controls_knobs.c. They run on a computer, not the board. From esp32/:

  make ut_controls_knobs

*/

#include "controls_knobs.h"
#include "unity.h"
#include <math.h>

void setUp(void)
{
}

void tearDown(void)
{
}

/*
  Overview:        A plain knob goes from exactly 0 to exactly 1.
  In scope:        controls_knob, and its dead zone at each end
  Out of scope:    The other knobs, which are built on it
  Stimulus:        Both ends, both edges of the dead zones, and points in between
  Pass conditions: Exactly 0 and 1 in the dead zones, and a straight line in between
*/
static void test_knob(void)
{
    TEST_ASSERT_EQUAL_FLOAT(0.0f, controls_knob(0.0f));
    TEST_ASSERT_EQUAL_FLOAT(0.0f, controls_knob(0.019f));
    TEST_ASSERT_EQUAL_FLOAT(1.0f, controls_knob(0.981f));
    TEST_ASSERT_EQUAL_FLOAT(1.0f, controls_knob(1.0f));

    TEST_ASSERT_FLOAT_WITHIN(1e-5f, 0.25f, controls_knob(0.26f));
    TEST_ASSERT_FLOAT_WITHIN(1e-5f, 0.50f, controls_knob(0.50f));
    TEST_ASSERT_FLOAT_WITHIN(1e-5f, 0.75f, controls_knob(0.74f));
}

/*
  Overview:        The Mix knob goes from only the input to a little more repeats than input.
  In scope:        controls_mix
  Out of scope:    The dead zones (test_knob)
  Stimulus:        Both ends and the middle
  Pass conditions: Exactly 0, then 0.3 and 0.6
*/
static void test_mix(void)
{
    TEST_ASSERT_EQUAL_FLOAT(0.0f, controls_mix(0.0f));
    TEST_ASSERT_FLOAT_WITHIN(1e-5f, 0.3f, controls_mix(0.5f));
    TEST_ASSERT_FLOAT_WITHIN(1e-5f, 0.6f, controls_mix(1.0f));
}

/*
  Overview:        The Feedback knob sets how many repeats there are until they are gone.
  In scope:        controls_feedback
  Out of scope:    The sound of the repeats (ut_fx_delay.c)
  Stimulus:        Fully left, just inside the dead zone, the middle and fully right. Then
                   every position in steps of 0.01
  Pass conditions: Exactly 0 for the first two. After sqrt(66) repeats in the middle, and 66 at the
                   right, the sound is 60 dB quieter (0.001). More turn never gives less
                   feedback, and it always stays below 1
*/
static void test_feedback(void)
{
    TEST_ASSERT_EQUAL_FLOAT(0.0f, controls_feedback(0.0f));
    TEST_ASSERT_EQUAL_FLOAT(0.0f, controls_feedback(0.019f)); // still in the dead zone
    TEST_ASSERT_FLOAT_WITHIN(1e-5f, 0.001f, powf(controls_feedback(0.5f), sqrtf(66.0f)));
    TEST_ASSERT_FLOAT_WITHIN(1e-5f, 0.001f, powf(controls_feedback(1.0f), 66.0f));

    float last = 0.0f;
    for (int i = 0; i <= 100; i++) {
        float feedback = controls_feedback((float)i / 100.0f);
        TEST_ASSERT_TRUE_MESSAGE(feedback >= last, "more turn gave less feedback");
        TEST_ASSERT_TRUE_MESSAGE(feedback < 1.0f, "the repeats would never fade");
        last = feedback;
    }
}

/*
  Overview:        The Note knob has four equal positions.
  In scope:        controls_note_index, far from the borders
  Out of scope:    Near a border (test_note_does_not_flicker_at_a_border)
  Stimulus:        The middle of each position and both ends, coming from every position
  Pass conditions: 0 to 3 in order, wherever it came from. Fully right is 3, not 4
*/
static void test_note_positions(void)
{
    const float turns[]    = {0.0f, 0.125f, 0.375f, 0.625f, 0.875f, 1.0f};
    const int   expected[] = {0, 0, 1, 2, 3, 3};
    for (int current = 0; current < 4; current++) {
        for (int k = 0; k < 6; k++) {
            TEST_ASSERT_EQUAL(expected[k], controls_note_index(turns[k], current));
        }
    }
}

/*
  Overview:        A noisy reading at a border does not switch the note back and forth.
  In scope:        How far past a border controls_note_index stays where it was
  Out of scope:    Far from the borders (test_note_positions)
  Stimulus:        0.015 and 0.025 past each of the three borders, going up and going down
  Pass conditions: Stays at 0.015, and changes at 0.025
*/
static void test_note_does_not_flicker_at_a_border(void)
{
    for (int below = 0; below < 3; below++) {
        int   above  = below + 1;
        float border = (float)above / 4.0f;
        TEST_ASSERT_EQUAL(below, controls_note_index(border + 0.015f, below));
        TEST_ASSERT_EQUAL(above, controls_note_index(border + 0.025f, below));
        TEST_ASSERT_EQUAL(above, controls_note_index(border - 0.015f, above));
        TEST_ASSERT_EQUAL(below, controls_note_index(border - 0.025f, above));
    }
}

/*
  Overview:        Each step of the click's volume sounds equally big.
  In scope:        controls_click_level
  Out of scope:    The sound of the click
  Stimulus:        Every volume from 0 to 9
  Pass conditions: Exactly 0 at 0, and 0.25 at 5. From 1 up, each is 3 dB (1.4125 times)
                   louder than the one before. The loudest is below 1, so it cannot clip
*/
static void test_click_level(void)
{
    TEST_ASSERT_EQUAL_FLOAT(0.0f, controls_click_level(0));
    TEST_ASSERT_FLOAT_WITHIN(1e-5f, 0.25f, controls_click_level(5));
    for (int volume = 2; volume <= 9; volume++) {
        float ratio = controls_click_level(volume) / controls_click_level(volume - 1);
        TEST_ASSERT_FLOAT_WITHIN(1e-3f, 1.4125f, ratio);
    }
    TEST_ASSERT_TRUE(controls_click_level(9) < 1.0f);
}

/*
  Overview:        The output gain moves in equal steps and stops at both ends.
  In scope:        controls_output_step, controls_output_gain
  Out of scope:    What the gain does to the sound (ut_output.c)
  Stimulus:        From 0 dB, 20 presses of +, then 40 of -
  Pass conditions: Ends at the highest, then at the lowest gain. 0 dB is exactly 1, 6 dB is about 2
                   and -20 dB is 0.1
*/
static void test_output_gain(void)
{
    int db = controls_output_step(0, 1);
    TEST_ASSERT_EQUAL(CONTROLS_OUTPUT_DB_STEP, db);

    for (int i = 0; i < 20; i++)
        db = controls_output_step(db, 1);
    TEST_ASSERT_EQUAL(CONTROLS_OUTPUT_DB_MAX, db);

    for (int i = 0; i < 40; i++)
        db = controls_output_step(db, -1);
    TEST_ASSERT_EQUAL(CONTROLS_OUTPUT_DB_MIN, db);

    TEST_ASSERT_EQUAL_FLOAT(1.0f, controls_output_gain(0));
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 2.0f, controls_output_gain(6));
    TEST_ASSERT_FLOAT_WITHIN(1e-5f, 0.1f, controls_output_gain(-20));
}

/*
  Overview:        The Note knob on its own sets both notes.
  In scope:        controls_notes_update without a switch
  Out of scope:    The borders between the notes (controls_note_index)
  Stimulus:        The knob in the second part, then in the last one
  Pass conditions: Both notes follow, and it never returns true
*/
static void test_notes_both(void)
{
    controls_notes_t notes = {0};
    TEST_ASSERT_FALSE(controls_notes_update(&notes, 0.4f, false, false));
    TEST_ASSERT_EQUAL(1, notes.delay);
    TEST_ASSERT_EQUAL(1, notes.tremolo);
    TEST_ASSERT_FALSE(controls_notes_update(&notes, 0.9f, false, false));
    TEST_ASSERT_EQUAL(3, notes.delay);
    TEST_ASSERT_EQUAL(3, notes.tremolo);
}

/*
  Overview:        While a switch is down, only its effect gets the new note.
  In scope:        Tremolo, Delay and both switches, and both directions of the knob
  Out of scope:    Turning it on and off
  Stimulus:        Each switch down, and the knob to another part
  Pass conditions: Only the notes of the switches that are down change
*/
static void test_notes_one(void)
{
    controls_notes_t notes = {0};
    controls_notes_update(&notes, 0.4f, false, false);

    controls_notes_update(&notes, 0.4f, false, true);
    TEST_ASSERT_TRUE(controls_notes_update(&notes, 0.6f, false, true));
    TEST_ASSERT_EQUAL(1, notes.delay);
    TEST_ASSERT_EQUAL(2, notes.tremolo);
    controls_notes_update(&notes, 0.6f, false, false);

    controls_notes_update(&notes, 0.6f, true, false);
    TEST_ASSERT_TRUE(controls_notes_update(&notes, 0.1f, true, false));
    TEST_ASSERT_EQUAL(0, notes.delay);
    TEST_ASSERT_EQUAL(2, notes.tremolo);
    controls_notes_update(&notes, 0.1f, false, false);

    controls_notes_update(&notes, 0.1f, true, true);
    TEST_ASSERT_TRUE(controls_notes_update(&notes, 0.9f, true, true));
    TEST_ASSERT_EQUAL(3, notes.delay);
    TEST_ASSERT_EQUAL(3, notes.tremolo);
}

/*
  Overview:        Noise on the knob is not a turn, so that a normal press still works.
  In scope:        A small and a larger move while a switch is down, and a second press
  Out of scope:    What a normal press does
  Stimulus:        Tremolo down at 0.40, then the knob at 0.42 and 0.45. Up, and down again at 0.45
  Pass conditions: True only at 0.45 in the first press. The second one counts from 0.45
*/
static void test_notes_ignore_noise(void)
{
    controls_notes_t notes = {0};
    controls_notes_update(&notes, 0.4f, false, false);
    TEST_ASSERT_FALSE(controls_notes_update(&notes, 0.40f, false, true));
    TEST_ASSERT_FALSE(controls_notes_update(&notes, 0.42f, false, true));
    TEST_ASSERT_TRUE(controls_notes_update(&notes, 0.45f, false, true));
    TEST_ASSERT_FALSE(controls_notes_update(&notes, 0.45f, false, false));
    TEST_ASSERT_FALSE(controls_notes_update(&notes, 0.45f, false, true));
}

/*
  Overview:        Letting go of a switch keeps the two notes different.
  In scope:        After the release, without and then with a turn of the knob
  Out of scope:    Setting them (test_notes_one)
  Stimulus:        Different notes, the switch up, then the knob to another part
  Pass conditions: Nothing changes until the knob moves, and then both change
*/
static void test_notes_stay_after_release(void)
{
    controls_notes_t notes = {0};
    controls_notes_update(&notes, 0.4f, false, true);
    TEST_ASSERT_EQUAL(1, notes.tremolo);
    controls_notes_update(&notes, 0.4f, false, false);
    TEST_ASSERT_EQUAL(0, notes.delay);
    TEST_ASSERT_EQUAL(1, notes.tremolo);
    controls_notes_update(&notes, 0.9f, false, false);
    TEST_ASSERT_EQUAL(3, notes.delay);
    TEST_ASSERT_EQUAL(3, notes.tremolo);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_knob);
    RUN_TEST(test_mix);
    RUN_TEST(test_feedback);
    RUN_TEST(test_note_positions);
    RUN_TEST(test_note_does_not_flicker_at_a_border);
    RUN_TEST(test_click_level);
    RUN_TEST(test_output_gain);
    RUN_TEST(test_notes_both);
    RUN_TEST(test_notes_one);
    RUN_TEST(test_notes_ignore_noise);
    RUN_TEST(test_notes_stay_after_release);
    return UNITY_END();
}
