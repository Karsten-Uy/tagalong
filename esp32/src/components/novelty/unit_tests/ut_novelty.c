/*

Unit tests for novelty.c: all the steps working together, through the public
functions only. They run on a computer, not the board. From esp32/:

  make ut_novelty

*/

#include "novelty.h"
#include "unity.h"
#include <math.h>
#include <stdlib.h>

// The real settings. The window is 4 hops long
#define SAMPLE_RATE_HZ 44100
#define HOP            256
#define BLOCK          128
#define WINDOW         1024
#define BINS           513

#define MAX_FRAMES 400

static const novelty_config_t config = {.hop_samples = HOP};

static novelty_t *novelty;
static float audio[WINDOW + MAX_FRAMES * HOP];
static float values[MAX_FRAMES];

// Unity runs this before each test, so every test starts with silence
void setUp(void)
{
    novelty = novelty_create(&config);
    TEST_ASSERT_NOT_NULL(novelty);
    for (int i = 0; i < WINDOW + MAX_FRAMES * HOP; i++) audio[i] = 0.0f;
}

void tearDown(void)
{
    free(novelty); // one block of memory, from calloc
}

// Runs the start of audio, enough for this many frames, and fills in values
static void run(int frames, int block)
{
    int samples = WINDOW + (frames - 1) * HOP;
    int count = 0;
    for (int i = 0; i < samples; i += block) {
        float value;
        if (novelty_process(novelty, &audio[i], block, &value)) values[count++] = value;
    }
    TEST_ASSERT_EQUAL(frames, count);
    for (int k = 0; k < frames; k++) TEST_ASSERT_TRUE(values[k] >= 0.0f);
}

// The first sample that only this frame and later ones have heard
static int newest_hop_of(int frame)
{
    return WINDOW + (frame - 1) * HOP;
}

// A 440 Hz note from start to the end of audio. fade_sec 0 = steady
static void add_note(int start, float amplitude, float fade_sec)
{
    for (int i = start; i < WINDOW + MAX_FRAMES * HOP; i++) {
        float sec = (float)(i - start) / SAMPLE_RATE_HZ;
        float level = fade_sec > 0.0f ? amplitude * expf(-sec / fade_sec) : amplitude;
        audio[i] += level * sinf(6.28318531f * fmodf(440.0f * sec, 1.0f));
    }
}

static float largest(int first, int last)
{
    float max = 0.0f;
    for (int k = first; k <= last; k++) max = fmaxf(max, values[k]);
    return max;
}

/*
  Overview:        Settings that cannot work are refused.
  In scope:        The checks in novelty_create
  Out of scope:    Running out of memory
  Stimulus:        A hop of 0, a negative one, one that does not divide into the
                   window, and one longer than the window
  Pass conditions: NULL each time
*/
static void test_bad_config_refused(void)
{
    const int bad_hops[] = {0, -256, 300, 2048};
    for (int k = 0; k < 4; k++) {
        novelty_config_t bad = {.hop_samples = bad_hops[k]};
        TEST_ASSERT_NULL(novelty_create(&bad));
    }
}

/*
  Overview:        A value comes once the window is full, and then once per hop.
  In scope:        When novelty_process returns true, and leaving value alone otherwise
  Out of scope:    What the values are
  Stimulus:        20 blocks of 128 samples
  Pass conditions: True on the 8th block (1024 samples), then on every second one.
                   value only changes when it returns true
*/
static void test_one_value_per_hop(void)
{
    for (int block = 1; block <= 20; block++) {
        float value = -1.0f;
        bool ready = novelty_process(novelty, audio, BLOCK, &value);
        TEST_ASSERT_EQUAL(block >= 8 && block % 2 == 0, ready);
        TEST_ASSERT_TRUE(ready ? value >= 0.0f : value == -1.0f);
    }
}

/*
  Overview:        Silence has no novelty.
  In scope:        An input of exactly 0
  Out of scope:    Background noise
  Stimulus:        100 frames of silence
  Pass conditions: Exactly 0 every time
*/
static void test_silence_is_zero(void)
{
    run(100, BLOCK);
    for (int k = 0; k < 100; k++) TEST_ASSERT_TRUE(values[k] == 0.0f);
}

/*
  Overview:        A click gives the numbers worked out by hand.
  In scope:        The Hann window, log compression, counting only increases, and the
                   mean over 20 frames
  Out of scope:    The first 20 frames (test_mean_before_it_is_full)
  Stimulus:        One sample of 1 after 40 frames of silence. A click has the same
                   magnitude in all 513 bins: the Hann window at its position, which
                   is 0.5, then 1, then 0.5, as the window moves past it
  Pass conditions: Flux is 513 ln(1.5), then 513 (ln(2) - ln(1.5)), then 0. The value is
                   flux minus the mean of the last 20, within 0.01
*/
static void test_click_by_hand(void)
{
    audio[newest_hop_of(40)] = 1.0f;
    run(60, BLOCK);

    float flux1 = BINS * logf(1.5f);
    float flux2 = BINS * (logf(2.0f) - logf(1.5f));
    TEST_ASSERT_TRUE(values[39] == 0.0f);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, flux1 - flux1 / 20.0f, values[40]);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, flux2 - (flux1 + flux2) / 20.0f, values[41]);
    TEST_ASSERT_TRUE(largest(42, 59) == 0.0f);
}

/*
  Overview:        The mean is right before there are 20 frames to average.
  In scope:        The start of the local mean
  Out of scope:    The mean once it is full (test_click_by_hand)
  Stimulus:        The same click, in the second frame
  Pass conditions: The mean is over 2 frames, so half the flux is left, within 0.01
*/
static void test_mean_before_it_is_full(void)
{
    audio[newest_hop_of(1)] = 1.0f;
    run(2, BLOCK);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, BINS * logf(1.5f) / 2.0f, values[1]);
}

/*
  Overview:        Sound that is already there at the start is not a new note.
  In scope:        The first frame, which has nothing to compare with
  Out of scope:    Notes that start later (test_note_start_is_the_peak)
  Stimulus:        A click that is already in the first frame
  Pass conditions: Exactly 0 for the first frame, and it counts as 0 in the mean of the
                   second: half the flux is left there, within 0.01
*/
static void test_first_frame_is_zero(void)
{
    audio[newest_hop_of(0)] = 1.0f;
    run(2, BLOCK);
    TEST_ASSERT_TRUE(values[0] == 0.0f);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, BINS * (logf(2.0f) - logf(1.5f)) / 2.0f, values[1]);
}

/*
  Overview:        The start of a note stands out; the note fading away does not.
  In scope:        What the novelty is for
  Out of scope:    Real recordings (model_tests/novelty)
  Stimulus:        A 440 Hz note that starts at frame 100 and fades with a time
                   constant of 0.3 s
  Pass conditions: 0 before it. The peak is above 40 (it is about 54), within 4
                   frames of the start, and everything after those is below 1% of it
*/
static void test_note_start_is_the_peak(void)
{
    add_note(newest_hop_of(100), 0.5f, 0.3f);
    run(300, BLOCK);
    float peak = largest(100, 103);
    TEST_ASSERT_TRUE(largest(0, 99) == 0.0f);
    TEST_ASSERT_TRUE(peak > 40.0f);
    TEST_ASSERT_TRUE(largest(104, 299) < 0.01f * peak);
}

/*
  Overview:        A quiet note still counts.
  In scope:        What log compression is for
  Out of scope:    The exact curve (test_click_by_hand)
  Stimulus:        The same note at 0.5 and at 0.05, 20 dB quieter
  Pass conditions: The quiet peak is more than 15% of the loud one (it is about 20%).
                   Without compression it would be 10%
*/
static void test_quiet_note_counts(void)
{
    add_note(newest_hop_of(30), 0.5f, 0.0f);
    run(40, BLOCK);
    float loud = largest(30, 33);

    tearDown();
    setUp();
    add_note(newest_hop_of(30), 0.05f, 0.0f);
    run(40, BLOCK);
    TEST_ASSERT_TRUE(largest(30, 33) > 0.15f * loud);
}

/*
  Overview:        The size of the audio blocks makes no difference.
  In scope:        Filling the buffer and moving it along
  Out of scope:    Blocks that do not divide into the hop, which are not allowed
  Stimulus:        The same note in blocks of 1, 64, 128 and 256 samples
  Pass conditions: Exactly the same values
*/
static void test_block_size_does_not_matter(void)
{
    static float expected[60];
    const int blocks[] = {1, 64, 256};
    add_note(5000, 0.5f, 0.3f);
    run(60, BLOCK);
    for (int k = 0; k < 60; k++) expected[k] = values[k];

    for (int b = 0; b < 3; b++) {
        tearDown();
        setUp();
        add_note(5000, 0.5f, 0.3f);
        run(60, blocks[b]);
        TEST_ASSERT_EQUAL_MEMORY(expected, values, sizeof(expected));
    }
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_bad_config_refused);
    RUN_TEST(test_one_value_per_hop);
    RUN_TEST(test_silence_is_zero);
    RUN_TEST(test_click_by_hand);
    RUN_TEST(test_mean_before_it_is_full);
    RUN_TEST(test_first_frame_is_zero);
    RUN_TEST(test_note_start_is_the_peak);
    RUN_TEST(test_quiet_note_counts);
    RUN_TEST(test_block_size_does_not_matter);
    return UNITY_END();
}
