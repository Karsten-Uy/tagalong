/*

Unit tests for controls_display.c. They run on a computer, not the board. From esp32/:

  make ut_controls_display

*/

#include "controls_display.h"
#include "controls_priv.h"
#include "unity.h"
#include <string.h>

static controls_display_t       display;
static controls_display_input_t input;
static char                     text[CONTROLS_DISPLAY_TEXT_SIZE];

void setUp(void)
{
    memset(&display, 0, sizeof(display));
    memset(&input, 0, sizeof(input));
    input.start_bpm = 120.0f;
}

void tearDown(void)
{
}

static const char *text_at(uint32_t now_ms)
{
    memset(text, 'x', sizeof(text)); // so that a text that was not written shows up
    controls_display_update(&display, now_ms, &input, text);
    text[CONTROLS_DISPLAY_TEXT_SIZE - 1] = '\0';
    return text;
}

/*
  Overview:        Without a beat, the starting tempo blinks.
  In scope:        Both parts of the blink, and the next one
  Out of scope:    Where the starting tempo comes from
  Stimulus:        No beat, start_bpm 120
  Pass Conditions: "120" up to DISPLAY_BLINK_ON_MS, "" after it, then "120" again
*/
static void test_start_blinks(void)
{
    TEST_ASSERT_EQUAL_STRING("120", text_at(0));
    TEST_ASSERT_EQUAL_STRING("120", text_at(DISPLAY_BLINK_ON_MS - 1));
    TEST_ASSERT_EQUAL_STRING("", text_at(DISPLAY_BLINK_ON_MS));
    TEST_ASSERT_EQUAL_STRING("120", text_at(DISPLAY_BLINK_MS));
}

/*
  Overview:        A tracked tempo changes only once in a while, so the last digit is calm.
  In scope:        The first tempo, one that is too soon, one that is due, and a new start
  Out of scope:    The tracker
  Stimulus:        Tempos close together, then a pause, then another tempo
  Pass Conditions: The first shows at once, the next after DISPLAY_BPM_MS, and the one after the
                   pause at once
*/
static void test_tracked_is_calm(void)
{
    input.tracked_bpm = 99.6f;
    TEST_ASSERT_EQUAL_STRING("100", text_at(700));
    input.tracked_bpm = 102.0f;
    TEST_ASSERT_EQUAL_STRING("100", text_at(700 + DISPLAY_BPM_MS - 1));
    TEST_ASSERT_EQUAL_STRING("102", text_at(700 + DISPLAY_BPM_MS));

    input.tracked_bpm = 0.0f;
    text_at(700 + DISPLAY_BPM_MS + 10);
    input.tracked_bpm = 90.0f;
    TEST_ASSERT_EQUAL_STRING("90", text_at(700 + DISPLAY_BPM_MS + 20));
}

/*
  Overview:        A held tempo shows, and not the tracked one.
  In scope:        Holding, changing it, and following again
  Out of scope:    How the player holds a tempo
  Stimulus:        Follow 100, hold 130, step to 131, then follow 95
  Pass Conditions: Each one shows at once
*/
static void test_held(void)
{
    input.tracked_bpm = 100.0f;
    text_at(0);
    input.held = true;
    input.held_bpm = 130.0f;
    TEST_ASSERT_EQUAL_STRING("130", text_at(10));
    input.held_bpm = 131.0f;
    TEST_ASSERT_EQUAL_STRING("131", text_at(20));

    input.held = false;
    input.tracked_bpm = 95.0f;
    TEST_ASSERT_EQUAL_STRING("95", text_at(30));
}

/*
  Overview:        A new output mode shows for a moment.
  In scope:        Both modes, and the end of the message
  Out of scope:    The Level button
  Stimulus:        Mixed at 10 ms, split again at 5000 ms
  Pass Conditions: Nothing at power-on; "both" and "SPLt" for DISPLAY_MESSAGE_MS, then the tempo
*/
static void test_output_mode(void)
{
    input.held = true;
    input.held_bpm = 130.0f;
    TEST_ASSERT_EQUAL_STRING("130", text_at(0));

    input.output_mixed = true;
    TEST_ASSERT_EQUAL_STRING("both", text_at(10));
    TEST_ASSERT_EQUAL_STRING("both", text_at(10 + DISPLAY_MESSAGE_MS - 1));
    TEST_ASSERT_EQUAL_STRING("130", text_at(10 + DISPLAY_MESSAGE_MS));

    input.output_mixed = false;
    TEST_ASSERT_EQUAL_STRING("SPLt", text_at(5000));
}

/*
  Overview:        A new order of the effects shows for a moment.
  In scope:        Both orders, and the end of the message
  Out of scope:    The Delay and Tremolo switches
  Stimulus:        Tremolo first at 10 ms, delay first again at 5000 ms
  Pass Conditions: Nothing at power-on; "t-d" and "d-t" for DISPLAY_MESSAGE_MS, then the tempo
*/
static void test_effect_order(void)
{
    input.held = true;
    input.held_bpm = 130.0f;
    TEST_ASSERT_EQUAL_STRING("130", text_at(0));

    input.tremolo_first = true;
    TEST_ASSERT_EQUAL_STRING("t-d", text_at(10));
    TEST_ASSERT_EQUAL_STRING("t-d", text_at(10 + DISPLAY_MESSAGE_MS - 1));
    TEST_ASSERT_EQUAL_STRING("130", text_at(10 + DISPLAY_MESSAGE_MS));

    input.tremolo_first = false;
    TEST_ASSERT_EQUAL_STRING("d-t", text_at(5000));
}

/*
  Overview:        The gain always fills the display.
  In scope:        Lowest, 0 and highest gain, and going back to the tempo
  Out of scope:    The gain itself
  Stimulus:        Volume sets the gain, then not any more
  Pass Conditions: "G-20", "G  0" and "G  6", then the tempo
*/
static void test_output_gain(void)
{
    input.held = true;
    input.held_bpm = 130.0f;
    input.sets_output = true;
    input.output_db = -20;
    TEST_ASSERT_EQUAL_STRING("G-20", text_at(0));
    input.output_db = 0;
    TEST_ASSERT_EQUAL_STRING("G  0", text_at(10));
    input.output_db = 6;
    TEST_ASSERT_EQUAL_STRING("G  6", text_at(20));

    input.sets_output = false;
    TEST_ASSERT_EQUAL_STRING("130", text_at(30));
}

/*
  Overview:        CLIP stays on for a moment after the last clipping.
  In scope:        Its start, a second clipping while it is on, and its end
  Out of scope:    Finding the clipping
  Stimulus:        clip_count goes up at 100 ms and at 600 ms
  Pass Conditions: "CLIP" until DISPLAY_MESSAGE_MS after the second one, then the tempo
*/
static void test_clip(void)
{
    input.held = true;
    input.held_bpm = 130.0f;
    text_at(0);
    input.clip_count = 3;
    TEST_ASSERT_EQUAL_STRING("CLIP", text_at(100));
    input.clip_count = 4;
    TEST_ASSERT_EQUAL_STRING("CLIP", text_at(600));
    TEST_ASSERT_EQUAL_STRING("CLIP", text_at(600 + DISPLAY_MESSAGE_MS - 1));
    TEST_ASSERT_EQUAL_STRING("130", text_at(600 + DISPLAY_MESSAGE_MS));
}

/*
  Overview:        When several things happen at once, the most important one shows.
  In scope:        The order of mode, gain and CLIP, and that a hidden CLIP still runs out
  Out of scope:    The tempo (the tests above)
  Stimulus:        A new mode, the gain and clipping together, then one less each time
  Pass Conditions: The mode, then the gain, and no late CLIP after that
*/
static void test_order(void)
{
    input.held = true;
    input.held_bpm = 130.0f;
    input.output_mixed = true;
    input.sets_output = true;
    input.output_db = -4;
    input.clip_count = 1;
    TEST_ASSERT_EQUAL_STRING("both", text_at(0));
    input.clip_count = 2;
    TEST_ASSERT_EQUAL_STRING("both", text_at(DISPLAY_MESSAGE_MS - 1));
    TEST_ASSERT_EQUAL_STRING("G -4", text_at(DISPLAY_MESSAGE_MS));
    input.sets_output = false;
    TEST_ASSERT_EQUAL_STRING("CLIP", text_at(DISPLAY_MESSAGE_MS + 1));

    input.sets_output = true;
    input.clip_count = 3;
    text_at(5000);
    input.sets_output = false;
    TEST_ASSERT_EQUAL_STRING("130", text_at(5000 + DISPLAY_MESSAGE_MS));
}

/*
  Overview:        Messages also end when the time starts over at 0, after 49 days.
  In scope:        The end of a message across that moment
  Out of scope:    The blink, which may jump once
  Stimulus:        A new mode just before the highest time
  Pass Conditions: "both" for DISPLAY_MESSAGE_MS, then the tempo
*/
static void test_time_starts_over(void)
{
    const uint32_t start_ms = UINT32_MAX - 99;
    input.held = true;
    input.held_bpm = 130.0f;
    input.output_mixed = true;
    TEST_ASSERT_EQUAL_STRING("both", text_at(start_ms));
    TEST_ASSERT_EQUAL_STRING("both", text_at(start_ms + DISPLAY_MESSAGE_MS - 1));
    TEST_ASSERT_EQUAL_STRING("130", text_at(start_ms + DISPLAY_MESSAGE_MS));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_start_blinks);
    RUN_TEST(test_tracked_is_calm);
    RUN_TEST(test_held);
    RUN_TEST(test_output_mode);
    RUN_TEST(test_effect_order);
    RUN_TEST(test_output_gain);
    RUN_TEST(test_clip);
    RUN_TEST(test_order);
    RUN_TEST(test_time_starts_over);
    return UNITY_END();
}
