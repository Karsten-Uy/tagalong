/*

Unit tests for click.c, through the public functions only. They run on a computer, not the
board. From esp32/:

  make ut_click

*/

#include "click.h"
#include "unity.h"
#include <math.h>
#include <string.h>

#define SAMPLE_RATE_HZ 44100
#define BLOCK          128
#define DELAY          441  // samples from a beat to its click: 10 ms
#define SOUND          4410 // samples in one click: 0.1 s
#define LEVEL          0.5f
#define BPM            120.0f
#define COUNT          12000 // samples in most tests: room for the delay and two clicks
#define PI_D           3.14159265358979

static const click_config_t config = {
    .sample_rate_hz = SAMPLE_RATE_HZ,
    .delay_sec = (float)DELAY / SAMPLE_RATE_HZ,
};

static click_t *click;
static float out[COUNT];

// Unity runs this before each test, so every test starts with a new click, turned on
void setUp(void)
{
    click = click_create(&config);
    TEST_ASSERT_NOT_NULL(click);
    click_set_enabled(click, true);
    click_set_level(click, LEVEL);
    memset(out, 0, sizeof(out));
}

void tearDown(void)
{
    click_destroy(click);
}

// Fills out[from] up to out[to] with the click, over a silent input, in blocks as in the firmware
static void run(int from, int to)
{
    static const float silence[BLOCK];
    while (from < to) {
        int count = to - from < BLOCK ? to - from : BLOCK;
        click_process(click, silence, &out[from], count);
        from += count;
    }
}

// How far into a beat this many samples is
static float phase_after(int samples, float bpm)
{
    return (float)((double)samples / SAMPLE_RATE_HZ * bpm / 60.0);
}

// One sample of a click at this level, worked out by hand: 1000 Hz, fading out over 10 ms
static float expected_sound(int i, float level)
{
    if (i < 0 || i >= SOUND) return 0.0f;
    double sec = (double)i / SAMPLE_RATE_HZ;
    return (float)(level * exp(-sec / 0.01) * sin(2.0 * PI_D * 1000.0 * sec));
}

// The first sample of the click in out[from] up to out[to], or -1 if it is silent. A sine starts
// at 0, so that is one before the first sample that is not
static int find_start(int from, int to)
{
    for (int i = from; i < to; i++) {
        if (out[i] != 0.0f) return i - 1;
    }
    return -1;
}

// Checks that out[from] up to out[to] is one whole click, and silent around it. The start may be
// one sample off, because times are rounded to whole samples
static void check_click(int from, int to, int start, float level)
{
    int found = find_start(from, to);
    TEST_ASSERT_INT_WITHIN(1, start, found);
    for (int i = from; i < to; i++) {
        TEST_ASSERT_FLOAT_WITHIN(1e-4f, expected_sound(i - found, level), out[i]);
    }
}

/*
  Overview:        Settings that cannot work are refused.
  In scope:        The checks in click_create
  Out of scope:    Running out of memory
  Stimulus:        A sample rate of 0 and below, a delay below 0, and a delay of 0
  Pass conditions: NULL for each, except for the delay of 0, which is fine
*/
static void test_bad_config_refused(void)
{
    const click_config_t zero_rate = {.sample_rate_hz = 0, .delay_sec = 0.01f};
    const click_config_t negative_rate = {.sample_rate_hz = -44100, .delay_sec = 0.01f};
    const click_config_t negative_delay = {.sample_rate_hz = 44100, .delay_sec = -0.01f};
    const click_config_t no_delay = {.sample_rate_hz = 44100, .delay_sec = 0.0f};
    TEST_ASSERT_NULL(click_create(&zero_rate));
    TEST_ASSERT_NULL(click_create(&negative_rate));
    TEST_ASSERT_NULL(click_create(&negative_delay));

    click_t *other = click_create(&no_delay);
    TEST_ASSERT_NOT_NULL(other);
    click_destroy(other);
}

/*
  Overview:        Destroying nothing is safe.
  In scope:        NULL in click_destroy
  Out of scope:    Whether all memory is freed
  Stimulus:        click_destroy(NULL)
  Pass conditions: No crash
*/
static void test_destroy_null(void)
{
    click_destroy(NULL);
}

/*
  Overview:        One beat gives one click with the right sound.
  In scope:        The pitch, the fade, the length, and that it plays only once
  Out of scope:    Beats that are heard about late
  Stimulus:        Silence before any beat, then a beat right now
  Pass conditions: Silent until DELAY after the beat. Then every sample matches the sound worked
                   out by hand, within 1e-4, and it is silent again after SOUND samples
*/
static void test_one_click_by_hand(void)
{
    run(0, 1000);
    TEST_ASSERT_EQUAL_INT(-1, find_start(0, 1000));

    click_beat(click, 0.0f, BPM);
    run(1000, COUNT);
    check_click(1000, COUNT, 1000 + DELAY, LEVEL);
}

/*
  Overview:        A new click makes no sound until it is turned on.
  In scope:        The settings after click_create
  Out of scope:    Turning it off later
  Stimulus:        A new click with a level but not turned on, and a beat
  Pass conditions: Silent
*/
static void test_starts_turned_off(void)
{
    click_destroy(click);
    click = click_create(&config);
    TEST_ASSERT_NOT_NULL(click);
    click_set_level(click, LEVEL);

    click_beat(click, 0.0f, BPM);
    run(0, COUNT);
    TEST_ASSERT_EQUAL_INT(-1, find_start(0, COUNT));
}

/*
  Overview:        Clicks are even, however late each beat is heard about.
  In scope:        Turning phase and bpm into samples, and taking them off the delay
  Out of scope:    Beats later than the delay
  Stimulus:        Beats heard about 0 to DELAY samples late, at 60, 120 and 220 bpm
  Pass conditions: Each click starts DELAY after its beat, within one sample
*/
static void test_even_when_late(void)
{
    const int late[] = {0, 1, 100, 256, 440, DELAY};
    const float bpms[] = {60.0f, 120.0f, 220.0f};
    for (int b = 0; b < 3; b++) {
        for (int i = 0; i < 6; i++) {
            click_beat(click, phase_after(late[i], bpms[b]), bpms[b]);
            run(0, COUNT);
            check_click(0, COUNT, DELAY - late[i], LEVEL);
        }
    }
}

/*
  Overview:        The wait is limited at both ends.
  In scope:        A beat heard about after its click should have started, and a phase below 0
  Out of scope:    Beats that are less late
  Stimulus:        A beat 1000 samples ago, then one 100 samples from now
  Pass conditions: The first click starts at once, and is not lost. The second starts after
                   DELAY, not later
*/
static void test_wait_is_limited(void)
{
    click_beat(click, phase_after(1000, BPM), BPM);
    run(0, COUNT);
    check_click(0, COUNT, 0, LEVEL);

    click_beat(click, phase_after(-100, BPM), BPM);
    run(0, COUNT);
    check_click(0, COUNT, DELAY, LEVEL);
}

/*
  Overview:        A beat without a tempo is ignored.
  In scope:        The bpm check in click_beat
  Out of scope:    Unusual tempos above 0
  Stimulus:        A bpm of 0 and below, first alone and then 100 samples after a good beat
  Pass conditions: Alone they give no click. After a good beat, its click still comes on time
*/
static void test_no_tempo_ignored(void)
{
    click_beat(click, 0.0f, 0.0f);
    click_beat(click, 0.0f, -120.0f);
    run(0, COUNT);
    TEST_ASSERT_EQUAL_INT(-1, find_start(0, COUNT));

    click_beat(click, 0.0f, BPM);
    run(0, 100);
    click_beat(click, 0.0f, 0.0f);
    click_beat(click, 0.0f, -120.0f);
    run(100, COUNT);
    check_click(0, COUNT, DELAY, LEVEL);
}

/*
  Overview:        Turning it off drops a planned click, and turning it on does not bring it back.
  In scope:        click_set_enabled while a click is planned
  Out of scope:    Turning it off while a click sounds
  Stimulus:        A beat, off before its click and on after it. Then a new beat. Then a beat
                   while off, with the click turned on before it is due
  Pass conditions: No click for the first beat, not even a late one. The others click on time
*/
static void test_off_while_planned(void)
{
    click_beat(click, 0.0f, BPM);
    click_set_enabled(click, false);
    run(0, DELAY + 100);
    click_set_enabled(click, true);
    run(DELAY + 100, COUNT);
    TEST_ASSERT_EQUAL_INT(-1, find_start(0, COUNT));

    click_beat(click, 0.0f, BPM);
    run(0, COUNT);
    check_click(0, COUNT, DELAY, LEVEL);

    click_set_enabled(click, false);
    click_beat(click, 0.0f, BPM);
    run(0, 100);
    click_set_enabled(click, true);
    run(100, COUNT);
    check_click(0, COUNT, DELAY, LEVEL);
}

/*
  Overview:        A click that is already sounding is left alone.
  In scope:        Turning it off, and a new level, in the middle of a click
  Out of scope:    Changes while a click is only planned
  Stimulus:        A click, turned off and set to full level 200 samples after it starts. Then
                   turned on again, with a new beat
  Pass conditions: The first click is the same as without the changes, to its end. The next one
                   has the new level
*/
static void test_changes_wait_for_the_next_click(void)
{
    click_beat(click, 0.0f, BPM);
    run(0, DELAY + 200);
    click_set_enabled(click, false);
    click_set_level(click, 1.0f);
    run(DELAY + 200, COUNT);
    check_click(0, COUNT, DELAY, LEVEL);

    click_set_enabled(click, true);
    click_beat(click, 0.0f, BPM);
    run(0, COUNT);
    check_click(0, COUNT, DELAY, 1.0f);
}

/*
  Overview:        The level is limited to 0 to 1.
  In scope:        click_set_level
  Out of scope:    Limiting the output
  Stimulus:        Levels of 2, 0 and -1, with a beat for each
  Pass conditions: 2 sounds like 1. 0 and -1 are silent
*/
static void test_level_limits(void)
{
    click_set_level(click, 2.0f);
    click_beat(click, 0.0f, BPM);
    run(0, COUNT);
    check_click(0, COUNT, DELAY, 1.0f);

    const float silent[] = {0.0f, -1.0f};
    for (int i = 0; i < 2; i++) {
        click_set_level(click, silent[i]);
        click_beat(click, 0.0f, BPM);
        run(0, COUNT);
        TEST_ASSERT_EQUAL_INT(-1, find_start(0, COUNT));
    }
}

/*
  Overview:        The click is added to the input, and the sum never goes past full scale.
  In scope:        Adding and limiting in click_process
  Out of scope:    The sound of the click
  Stimulus:        A click at full level over a constant input of 0.9, then of -0.9
  Pass conditions: Each sample is the input plus the click, limited to -1 to 1. Both limits are
                   reached, and the input is unchanged where there is no click
*/
static void test_added_and_limited(void)
{
    static float in[COUNT];
    static float alone[COUNT];
    click_set_level(click, 1.0f);
    click_beat(click, 0.0f, BPM);
    run(0, COUNT);
    memcpy(alone, out, sizeof(alone));

    const float inputs[] = {0.9f, -0.9f};
    for (int k = 0; k < 2; k++) {
        float highest = 0.0f;
        for (int i = 0; i < COUNT; i++) in[i] = inputs[k];
        click_beat(click, 0.0f, BPM);
        click_process(click, in, out, COUNT);
        for (int i = 0; i < COUNT; i++) {
            float sum = inputs[k] + alone[i];
            float expected = sum > 1.0f ? 1.0f : sum < -1.0f ? -1.0f : sum;
            TEST_ASSERT_FLOAT_WITHIN(1e-6f, expected, out[i]);
            if (fabsf(out[i]) > highest) highest = fabsf(out[i]);
        }
        TEST_ASSERT_EQUAL_FLOAT(1.0f, highest);
        TEST_ASSERT_EQUAL_FLOAT(inputs[k], out[0]);
        TEST_ASSERT_EQUAL_FLOAT(inputs[k], out[COUNT - 1]);
    }
}

/*
  Overview:        The block size does not matter, and in and out may be the same.
  In scope:        Carrying wait and pos over from one block to the next
  Out of scope:    Beats in the middle of a block
  Stimulus:        The same input and beat in blocks of 1, 7, BLOCK and COUNT samples, and in place
  Pass conditions: The output is the same to the last bit
*/
static void test_block_size_and_in_place(void)
{
    static float in[COUNT];
    static float whole[COUNT];
    for (int i = 0; i < COUNT; i++) in[i] = 0.3f * sinf((float)i * 0.05f);
    click_beat(click, 0.0f, BPM);
    click_process(click, in, whole, COUNT);
    TEST_ASSERT_TRUE(memcmp(whole, in, sizeof(in)) != 0);

    const int blocks[] = {1, 7, BLOCK};
    for (int b = 0; b < 3; b++) {
        click_beat(click, 0.0f, BPM);
        for (int i = 0; i < COUNT; i += blocks[b]) {
            click_process(click, &in[i], &out[i], COUNT - i < blocks[b] ? COUNT - i : blocks[b]);
        }
        TEST_ASSERT_EQUAL_MEMORY(whole, out, sizeof(out));
    }

    click_beat(click, 0.0f, BPM);
    click_process(click, in, in, COUNT);
    TEST_ASSERT_EQUAL_MEMORY(whole, in, sizeof(in));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_bad_config_refused);
    RUN_TEST(test_destroy_null);
    RUN_TEST(test_one_click_by_hand);
    RUN_TEST(test_starts_turned_off);
    RUN_TEST(test_even_when_late);
    RUN_TEST(test_wait_is_limited);
    RUN_TEST(test_no_tempo_ignored);
    RUN_TEST(test_off_while_planned);
    RUN_TEST(test_changes_wait_for_the_next_click);
    RUN_TEST(test_level_limits);
    RUN_TEST(test_added_and_limited);
    RUN_TEST(test_block_size_and_in_place);
    return UNITY_END();
}
