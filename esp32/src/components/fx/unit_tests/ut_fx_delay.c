/*

Unit tests for fx_delay.c, through the public functions only. They run on a
computer, not the board. From esp32/:

  make ut_fx_delay

*/

#include "fx_delay.h"
#include "fx_priv.h" // for the limits and the crossfade settings
#include "unity.h"
#include <math.h>

#define SAMPLE_RATE_HZ 44100
#define TEMPO_MIN      60.0f
#define BLOCK          128
#define BEAT_120       22050  // samples in one beat at 120 bpm
#define LONGEST        176400 // a whole note at 60 bpm
#define MAX_SAMPLES    180000
#define FADE           ((int)(DELAY_CROSSFADE_TIME_SEC * SAMPLE_RATE_HZ + 0.5f)) // samples

static const fx_delay_config_t config = {
    .sample_rate_hz = SAMPLE_RATE_HZ,
    .tempo_min_bpm  = TEMPO_MIN,
};

static fx_delay_t *delay;
static float in[MAX_SAMPLES];
static float out[MAX_SAMPLES];

// Unity runs this before each test, so every test starts with a new delay and
// silence. The note is set here, so that a new DELAY_DEFAULT_NOTE breaks no test.
void setUp(void)
{
    delay = fx_delay_create(&config);
    TEST_ASSERT_NOT_NULL(delay);
    fx_delay_set_note(delay, FX_NOTE_QUARTER);
    fx_delay_reset(delay);
    for (int i = 0; i < MAX_SAMPLES; i++) in[i] = 0.0f;
}

void tearDown(void)
{
    fx_delay_destroy(delay);
}

// Runs in[first] up to in[last - 1], one block at a time
static void run(int first, int last, int block)
{
    for (int i = first; i < last; i += block) {
        int count = last - i < block ? last - i : block;
        fx_delay_process(delay, &in[i], &out[i], count);
    }
}

// Only the repeats, only one of them, and no gliding from the old settings
static void one_repeat(float bpm, fx_note_t note)
{
    fx_delay_set_bpm(delay, bpm);
    fx_delay_set_note(delay, note);
    fx_delay_set_mix(delay, 1.0f);
    fx_delay_set_feedback(delay, 0.0f);
    fx_delay_reset(delay);
}

// Where a click at sample 0 comes out again. Between two samples it is split over
// both, so this is their average position. -1 if it did not come out whole
static float repeat_time(void)
{
    in[0] = 1.0f;
    run(0, MAX_SAMPLES, BLOCK);
    float  total = 0.0f;
    double moment = 0.0;
    for (int i = 0; i < MAX_SAMPLES; i++) {
        total += out[i];
        moment += (double)out[i] * i;
    }
    return fabsf(total - 1.0f) < 1e-3f ? (float)moment : -1.0f;
}

// A slow ramp, so that input minus output shows the delay time
#define SLOPE (1.0f / 262144.0f) // a power of 2, so that the ramp is exact

static void make_ramp(void)
{
    for (int i = 0; i < MAX_SAMPLES; i++) in[i] = (float)i * SLOPE;
}

// The delay time in samples, once the ramp has come out. During a crossfade, the
// average of both times
static float delay_at(int i)
{
    return (in[i] - out[i]) / SLOPE;
}

/*
  Overview:        Settings that cannot work are refused.
  In scope:        The checks in fx_delay_create
  Out of scope:    Running out of memory
  Stimulus:        A sample rate and a slowest tempo of 0 and below
  Pass conditions: NULL each time
*/
static void test_bad_config_refused(void)
{
    const fx_delay_config_t bad[] = {
        {.sample_rate_hz = 0, .tempo_min_bpm = TEMPO_MIN},
        {.sample_rate_hz = -1, .tempo_min_bpm = TEMPO_MIN},
        {.sample_rate_hz = SAMPLE_RATE_HZ, .tempo_min_bpm = 0.0f},
        {.sample_rate_hz = SAMPLE_RATE_HZ, .tempo_min_bpm = -60.0f},
    };
    for (int k = 0; k < 4; k++) TEST_ASSERT_NULL(fx_delay_create(&bad[k]));
}

/*
  Overview:        A click repeats on every beat, half as loud each time.
  In scope:        The starting settings except the note, feedback, and the mix
  Out of scope:    Other settings
  Stimulus:        One sample of 1 into a new delay: 120 bpm, quarter note, half mix,
                   half feedback
  Pass conditions: 0.5 straight away, then 0.5, 0.25, 0.125, ... every 22050 samples, and
                   nothing in between, all within 1e-5
*/
static void test_repeats_by_hand(void)
{
    in[0] = 1.0f;
    run(0, MAX_SAMPLES, BLOCK);

    float expected = 0.5f;
    for (int i = 0; i < MAX_SAMPLES; i++) {
        bool on_beat = i % BEAT_120 == 0;
        TEST_ASSERT_FLOAT_WITHIN(1e-5f, on_beat ? expected : 0.0f, out[i]);
        if (on_beat && i > 0) expected *= 0.5f;
    }
}

/*
  Overview:        Every note gives the right time between repeats.
  In scope:        The table of note lengths, and times between two samples
  Out of scope:    Other tempos (test_tempo_sets_the_time)
  Stimulus:        A click at 120 bpm with each note
  Pass conditions: The repeat is that many beats later, within 0.05 samples
*/
static void test_note_lengths(void)
{
    const float beats[FX_NOTE_COUNT] = {4.0f, 2.0f, 1.0f, 0.75f, 0.5f, 1.0f / 3.0f, 0.25f};
    for (int note = 0; note < FX_NOTE_COUNT; note++) {
        one_repeat(120.0f, (fx_note_t)note);
        TEST_ASSERT_FLOAT_WITHIN(0.05f, beats[note] * BEAT_120, repeat_time());
    }
}

/*
  Overview:        The tempo sets the time, up to the longest that fits in memory.
  In scope:        The tempo formula, splitting a click over two samples, and the limit
  Out of scope:    Changing tempo while playing (test_tempo_change_glides)
  Stimulus:        Quarter notes at 101 bpm (26198.02 samples), then whole notes at 60 bpm,
                   the slowest allowed, and at 30 bpm
  Pass conditions: Each at 60 / bpm seconds per beat, within 0.05 samples, except that
                   30 bpm gives the longest time instead
*/
static void test_tempo_sets_the_time(void)
{
    one_repeat(101.0f, FX_NOTE_QUARTER);
    TEST_ASSERT_FLOAT_WITHIN(0.05f, 60.0f / 101.0f * SAMPLE_RATE_HZ, repeat_time());
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.98f, out[26198]);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.02f, out[26199]);

    one_repeat(60.0f, FX_NOTE_WHOLE);
    TEST_ASSERT_FLOAT_WITHIN(0.05f, LONGEST, repeat_time());
    one_repeat(30.0f, FX_NOTE_WHOLE);
    TEST_ASSERT_FLOAT_WITHIN(0.05f, LONGEST, repeat_time());
}

/*
  Overview:        A tempo or note that makes no sense is ignored.
  In scope:        The checks in set_bpm and set_note
  Out of scope:    Mix and feedback, which are limited instead
  Stimulus:        0 bpm (a tracker with no beat), -5 bpm, and notes just outside the list
  Pass conditions: The time between repeats stays the same
*/
static void test_bad_tempo_and_note_ignored(void)
{
    one_repeat(120.0f, FX_NOTE_EIGHTH);
    fx_delay_set_bpm(delay, 0.0f);
    fx_delay_set_bpm(delay, -5.0f);
    fx_delay_set_note(delay, FX_NOTE_COUNT);
    fx_delay_set_note(delay, (fx_note_t)-1);
    fx_delay_reset(delay);
    TEST_ASSERT_FLOAT_WITHIN(0.05f, BEAT_120 / 2, repeat_time());
}

/*
  Overview:        The mix goes from only the input to only the repeats.
  In scope:        Both ends of the mix, and its limits
  Out of scope:    Half mix (test_repeats_by_hand)
  Stimulus:        A click, with a mix of -1 (limited to 0) and of 2 (limited to 1)
  Pass conditions: Only the click, exactly; then only the first repeat, at full volume
*/
static void test_mix_ends_and_limits(void)
{
    in[0] = 1.0f;
    fx_delay_set_feedback(delay, 0.0f);

    fx_delay_set_mix(delay, -1.0f);
    fx_delay_reset(delay);
    run(0, 2 * BEAT_120, BLOCK);
    TEST_ASSERT_EQUAL_MEMORY(in, out, 2 * BEAT_120 * sizeof(float));

    fx_delay_set_mix(delay, 2.0f);
    fx_delay_reset(delay);
    run(0, 2 * BEAT_120, BLOCK);
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, 0.0f, out[0]);
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, 1.0f, out[BEAT_120]);
}

/*
  Overview:        The repeats always fade, whatever the feedback is set to.
  In scope:        The limits of the feedback
  Out of scope:    Half feedback (test_repeats_by_hand)
  Stimulus:        A click, with a feedback of 5, and of -1 (limited to 0)
  Pass conditions: Each repeat is DELAY_MAX_FEEDBACK times the last, and that is below 1.
                   With -1 there is no second repeat
*/
static void test_feedback_limits(void)
{
    TEST_ASSERT_TRUE(DELAY_MAX_FEEDBACK < 1.0f);
    in[0] = 1.0f;
    fx_delay_set_mix(delay, 1.0f);

    fx_delay_set_feedback(delay, 5.0f);
    fx_delay_reset(delay);
    run(0, 4 * BEAT_120, BLOCK);
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, DELAY_MAX_FEEDBACK, out[2 * BEAT_120]);
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, DELAY_MAX_FEEDBACK * DELAY_MAX_FEEDBACK, out[3 * BEAT_120]);

    fx_delay_set_feedback(delay, -1.0f);
    fx_delay_reset(delay);
    run(0, 4 * BEAT_120, BLOCK);
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, 0.0f, out[2 * BEAT_120]);
}

/*
  Overview:        Turning it off and on fades, and gives back the untouched input.
  In scope:        The on/off fade
  Out of scope:    What the repeats do meanwhile (test_records_while_off)
  Stimulus:        A steady 0.5 with a mix of 1, before the first repeat, so that the
                   output is 0 when on and 0.5 when off. Off after 1000 samples, on again
                   after 11000
  Pass conditions: No step above 0.001, a time constant of 20 ms (63% of the way, within
                   1%), then within 0.001 of 0.5 and of 0
*/
static void test_on_off_fades(void)
{
    for (int i = 0; i < MAX_SAMPLES; i++) in[i] = 0.5f;
    one_repeat(120.0f, FX_NOTE_QUARTER);

    run(0, 1000, BLOCK);
    fx_delay_set_enabled(delay, false);
    run(1000, 11000, BLOCK);
    fx_delay_set_enabled(delay, true);
    run(11000, 21000, BLOCK);

    for (int i = 1; i < 21000; i++) TEST_ASSERT_FLOAT_WITHIN(0.001f, out[i - 1], out[i]);
    TEST_ASSERT_FLOAT_WITHIN(0.005f, 0.5f * 0.632f, out[1000 + 882]);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.5f, out[10999]);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.0f, out[20999]);
}

/*
  Overview:        The mix and the feedback fade to a new value too.
  In scope:        Smoothing of both
  Out of scope:    The first sample after a reset, which does not fade
  Stimulus:        A steady 0.25. The mix goes from 1 to 0 before the first repeat. Then
                   a new start with only repeats, where the feedback goes from 0 to 0.5
                   in the second beat, which is heard in the third
  Pass conditions: No step above 0.001 where they change, and the right level after
*/
static void test_mix_and_feedback_fade(void)
{
    for (int i = 0; i < MAX_SAMPLES; i++) in[i] = 0.25f;
    one_repeat(120.0f, FX_NOTE_QUARTER);
    run(0, 1000, BLOCK);
    fx_delay_set_mix(delay, 0.0f);
    run(1000, 11000, BLOCK);
    for (int i = 1; i < 11000; i++) TEST_ASSERT_FLOAT_WITHIN(0.001f, out[i - 1], out[i]);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.25f, out[10999]);

    one_repeat(120.0f, FX_NOTE_QUARTER);
    int change = BEAT_120 + 1000;
    run(0, change, BLOCK);
    fx_delay_set_feedback(delay, 0.5f);
    run(change, 3 * BEAT_120, BLOCK);
    for (int i = BEAT_120 + 1; i < 3 * BEAT_120; i++) {
        TEST_ASSERT_FLOAT_WITHIN(0.001f, out[i - 1], out[i]);
    }
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.375f, out[3 * BEAT_120 - 1]);
}

/*
  Overview:        It keeps recording while it is off.
  In scope:        The buffer while turned off
  Out of scope:    The fade (test_on_off_fades)
  Stimulus:        A click while it is off, then on before the repeat is due
  Pass conditions: The repeat is there, at full volume
*/
static void test_records_while_off(void)
{
    one_repeat(120.0f, FX_NOTE_QUARTER);
    fx_delay_set_enabled(delay, false);
    fx_delay_reset(delay);
    in[0] = 1.0f;
    run(0, 1000, BLOCK);
    fx_delay_set_enabled(delay, true);
    run(1000, 2 * BEAT_120, BLOCK);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 1.0f, out[0]);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 1.0f, out[BEAT_120]);
}

/*
  Overview:        After a small tempo change the time glides to the new one, and stays there.
  In scope:        DELAY_MAX_STEP, both ways
  Out of scope:    A large change (test_large_change_crossfades)
  Stimulus:        A slow ramp, so that input minus output shows the delay time. From
                   120 to 119 bpm (185 samples longer), and then back
  Pass conditions: Over each block the time moves by at most DELAY_MAX_STEP per sample (and
                   25% for float rounding). It is on its way after 5000 samples, and within
                   0.1 samples of the new time after 30000
*/
static void test_tempo_change_glides(void)
{
    const float other = 60.0f / 119.0f * SAMPLE_RATE_HZ;
    make_ramp();
    one_repeat(120.0f, FX_NOTE_QUARTER);

    run(0, 30000, BLOCK);
    fx_delay_set_bpm(delay, 119.0f);
    run(30000, 60000, BLOCK);
    fx_delay_set_bpm(delay, 120.0f);
    run(60000, 90000, BLOCK);

    float most = DELAY_MAX_STEP * BLOCK * 1.25f;
    for (int i = 29000; i < 90000; i += BLOCK) {
        TEST_ASSERT_FLOAT_WITHIN(most, delay_at(i - BLOCK), delay_at(i));
    }
    TEST_ASSERT_FLOAT_WITHIN(0.1f, BEAT_120, delay_at(29999));
    TEST_ASSERT_FLOAT_WITHIN(15.0f, BEAT_120 + 50, delay_at(35000));
    TEST_ASSERT_FLOAT_WITHIN(0.1f, other, delay_at(59999));
    TEST_ASSERT_FLOAT_WITHIN(0.1f, BEAT_120, delay_at(89999));
}

/*
  Overview:        After a large change the old time fades out while the new one fades in.
  In scope:        The two reads, the length and shape of the fade, both directions
  Out of scope:    Which changes are large (test_crossfade_threshold)
  Stimulus:        A click with a beat of 22050 samples, then of 24500 (108 bpm), where the
                   change comes 1000 samples before the click is due. Then the other way
  Pass conditions: The click comes out at both times and nowhere in between. Each is as
                   loud as its share of the fade at that moment, within 0.002
*/
static void test_large_change_crossfades(void)
{
    const float bpm[2]  = {120.0f, 108.0f};
    const int   time[2] = {BEAT_120, 24500};
    const int   change  = BEAT_120 - 1000;

    for (int old = 0; old < 2; old++) {
        int new = 1 - old;
        one_repeat(bpm[old], FX_NOTE_QUARTER);
        in[0] = 1.0f;
        run(0, change, BLOCK);
        fx_delay_set_bpm(delay, bpm[new]);
        run(change, 30000, BLOCK);

        for (int i = 0; i < 30000; i++) {
            float share = (float)(i - change + 1) / FADE; // of the new time
            float expected = i == time[old] ? 1.0f - share : i == time[new] ? share : 0.0f;
            TEST_ASSERT_FLOAT_WITHIN(0.002f, expected, out[i]);
        }
    }
}

/*
  Overview:        Only a change above the threshold crossfades. A smaller one glides.
  In scope:        DELAY_CROSSFADE_THRESHOLD_SEC, for shorter and longer times
  Out of scope:    The glide and the fade themselves
  Stimulus:        A ramp, as in test_tempo_change_glides, and changes of 0.9 and 1.1 times
                   the threshold, both ways
  Pass conditions: Just after a fade would be over, the larger changes are finished, within
                   0.1 samples. The smaller ones have moved DELAY_MAX_STEP per sample,
                   within 25%
*/
static void test_crossfade_threshold(void)
{
    const float changes[] = {0.9f, -0.9f, 1.1f, -1.1f};
    make_ramp();

    for (int k = 0; k < 4; k++) {
        float moved = changes[k] * DELAY_CROSSFADE_THRESHOLD_SEC * SAMPLE_RATE_HZ;
        one_repeat(120.0f, FX_NOTE_QUARTER);
        run(0, 30000, BLOCK);
        fx_delay_set_bpm(delay, 60.0f * SAMPLE_RATE_HZ / (BEAT_120 + moved));
        run(30000, 30000 + FADE + 10, BLOCK);

        bool  fades = fabsf(changes[k]) > 1.0f;
        float glide = copysignf(DELAY_MAX_STEP * FADE, moved);
        TEST_ASSERT_FLOAT_WITHIN(fades ? 0.1f : fabsf(0.25f * glide), fades ? moved : glide,
                                 delay_at(30000 + FADE + 9) - BEAT_120);
    }
}

/*
  Overview:        A change during a crossfade waits until that fade is over.
  In scope:        Keeping the time being faded to, and what follows the fade
  Out of scope:    A single change (test_large_change_crossfades)
  Stimulus:        A ramp. From 120 to 96 bpm, and 2000 samples later to 150 bpm (a large
                   change) or to 96.3 bpm (a small one)
  Pass conditions: The first fade reaches 96 bpm in a straight line, within 5 samples.
                   Then 150 bpm gets a fade of its own, and 96.3 bpm a glide
*/
static void test_change_during_crossfade(void)
{
    const float first = 60.0f / 96.0f * SAMPLE_RATE_HZ;
    const float bpm[] = {150.0f, 96.3f};
    make_ramp();

    for (int k = 0; k < 2; k++) {
        one_repeat(120.0f, FX_NOTE_QUARTER);
        run(0, 30000, BLOCK);
        fx_delay_set_bpm(delay, 96.0f);
        run(30000, 32000, BLOCK);
        fx_delay_set_bpm(delay, bpm[k]);
        run(32000, 60000, BLOCK);

        for (int i = 0; i < FADE; i++) {
            float share = (float)(i + 1) / FADE;
            TEST_ASSERT_FLOAT_WITHIN(5.0f, BEAT_120 + share * (first - BEAT_120), delay_at(30000 + i));
        }
        float second = 60.0f / bpm[k] * SAMPLE_RATE_HZ;
        float halfway = k == 0 ? (first + second) / 2.0f : first - DELAY_MAX_STEP * FADE / 2;
        TEST_ASSERT_FLOAT_WITHIN(10.0f, halfway, delay_at(30000 + FADE + FADE / 2));
        TEST_ASSERT_FLOAT_WITHIN(0.1f, second, delay_at(59999));
    }
}

/*
  Overview:        Turning it off works as usual during a crossfade.
  In scope:        The on/off fade, which goes on next to the crossfade
  Out of scope:    The mix and the feedback, which are smoothed in the same way
  Stimulus:        A steady 0.5 with a mix of 1, before the first repeat. Off and a large
                   change of tempo at the same time
  Pass conditions: The same fade as in test_on_off_fades
*/
static void test_off_during_crossfade(void)
{
    for (int i = 0; i < MAX_SAMPLES; i++) in[i] = 0.5f;
    one_repeat(120.0f, FX_NOTE_QUARTER);
    run(0, 1000, BLOCK);
    fx_delay_set_enabled(delay, false);
    fx_delay_set_bpm(delay, 96.0f);
    run(1000, 11000, BLOCK);

    for (int i = 1; i < 11000; i++) TEST_ASSERT_FLOAT_WITHIN(0.001f, out[i - 1], out[i]);
    TEST_ASSERT_FLOAT_WITHIN(0.005f, 0.5f * 0.632f, out[1000 + 882]);
    TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.5f, out[10999]);
}

/*
  Overview:        A reset stops a crossfade.
  In scope:        A reset halfway through a fade
  Out of scope:    Clearing the sound (test_reset_forgets)
  Stimulus:        Sixteenths from 60 to 150 bpm (4410 samples). Halfway through that fade,
                   100 bpm (6615 samples) and a reset, then a click
  Pass conditions: One whole repeat, at 100 bpm, and nothing at 150 bpm
*/
static void test_reset_stops_crossfade(void)
{
    one_repeat(60.0f, FX_NOTE_SIXTEENTH);
    fx_delay_set_bpm(delay, 150.0f);
    run(0, FADE / 2, BLOCK);
    fx_delay_set_bpm(delay, 100.0f);
    fx_delay_reset(delay);

    in[0] = 1.0f;
    run(0, 20000, BLOCK);
    for (int i = 0; i < 20000; i++) TEST_ASSERT_FLOAT_WITHIN(1e-3f, i == 6615 ? 1.0f : 0.0f, out[i]);
}

/*
  Overview:        The output never goes outside -1 to 1, however loud it gets.
  In scope:        The limits on the output and on what is stored
  Out of scope:    How the distortion sounds
  Stimulus:        A steady 1, then a steady -1, with the most feedback, for 4 beats each
  Pass conditions: Always within -1 to 1. Half a beat after the input stops, the
                   repeats are not above 1 either, so the stored sound was limited too
*/
static void test_output_is_limited(void)
{
    fx_delay_set_feedback(delay, 1.0f);
    fx_delay_reset(delay);
    for (int i = 0; i < 4 * BEAT_120; i++) in[i] = 1.0f;
    run(0, 5 * BEAT_120, BLOCK);
    for (int i = 0; i < 5 * BEAT_120; i++) TEST_ASSERT_TRUE(fabsf(out[i]) <= 1.0f);
    // Half mix of a repeat that was limited to 1
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, 0.5f, out[4 * BEAT_120 + BEAT_120 / 2]);

    fx_delay_reset(delay);
    for (int i = 0; i < 4 * BEAT_120; i++) in[i] = -1.0f;
    run(0, 5 * BEAT_120, BLOCK);
    for (int i = 0; i < 5 * BEAT_120; i++) TEST_ASSERT_TRUE(fabsf(out[i]) <= 1.0f);
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, -0.5f, out[4 * BEAT_120 + BEAT_120 / 2]);

    // The output has its own limit, for input that is too loud before it is mixed
    in[0] = 4.0f;
    in[1] = -4.0f;
    run(0, 2, 2);
    TEST_ASSERT_TRUE(out[0] == 1.0f && out[1] == -1.0f);
}

/*
  Overview:        The sound stays right each time the buffer starts again.
  In scope:        Wrapping of both reads and of the write, at the longest delay
  Out of scope:    The real sample rate, where wrapping once takes 4 s
  Stimulus:        A 1000 Hz sample rate and 61 bpm at the slowest, so the buffer is short
                   and the longest delay, 3934.43 samples, is not a whole number. A
                   different value in every sample, for about 10 times round the buffer
  Pass conditions: Each output is the two samples around that delay, blended by hand,
                   within 0.001
*/
static void test_buffer_wraps(void)
{
    const fx_delay_config_t small = {.sample_rate_hz = 1000, .tempo_min_bpm = 61.0f};
    const float time = 4.0f * 60.0f / 61.0f * 1000.0f;
    const int   whole = (int)time;
    const float frac = time - (float)whole;

    fx_delay_destroy(delay); // the one from setUp
    delay = fx_delay_create(&small);
    TEST_ASSERT_NOT_NULL(delay);
    one_repeat(61.0f, FX_NOTE_WHOLE);
    for (int i = 0; i < 40000; i++) in[i] = (float)(i * 7919 % 2003) / 2003.0f - 0.5f;
    run(0, 40000, BLOCK);

    for (int i = whole + 1; i < 40000; i++) {
        float expected = (1.0f - frac) * in[i - whole] + frac * in[i - whole - 1];
        TEST_ASSERT_FLOAT_WITHIN(0.001f, expected, out[i]);
    }
}

/*
  Overview:        A reset forgets all past audio.
  In scope:        Clearing the whole buffer
  Out of scope:    Jumping to the settings, which most tests here rely on
  Stimulus:        More than a whole buffer of loud sound, a reset, then silence for as long
  Pass conditions: Exactly 0 throughout, with the longest delay
*/
static void test_reset_forgets(void)
{
    fx_delay_set_bpm(delay, 60.0f);
    fx_delay_set_note(delay, FX_NOTE_WHOLE);
    for (int i = 0; i < MAX_SAMPLES; i++) in[i] = 0.5f;
    run(0, MAX_SAMPLES, BLOCK);

    fx_delay_reset(delay);
    for (int i = 0; i < MAX_SAMPLES; i++) in[i] = 0.0f;
    run(0, MAX_SAMPLES, BLOCK);
    for (int i = 0; i < MAX_SAMPLES; i++) TEST_ASSERT_TRUE(out[i] == 0.0f);
}

/*
  Overview:        Block size and writing over the input make no difference.
  In scope:        Any num_samples, and in and out being the same array
  Out of scope:    Settings that change in the middle of a block
  Stimulus:        A 440 Hz note in blocks of 128, of 1 and of 1000, and then in place
  Pass conditions: Exactly the same output
*/
static void test_block_size_and_in_place(void)
{
    static float expected[4 * BEAT_120];
    const int count = 4 * BEAT_120;
    for (int i = 0; i < count; i++) in[i] = 0.5f * sinf(6.28318531f * fmodf(i * 440.0f / SAMPLE_RATE_HZ, 1.0f));

    fx_delay_reset(delay);
    run(0, count, BLOCK);
    for (int i = 0; i < count; i++) expected[i] = out[i];

    const int blocks[] = {1, 1000};
    for (int b = 0; b < 2; b++) {
        fx_delay_reset(delay);
        run(0, count, blocks[b]);
        TEST_ASSERT_EQUAL_MEMORY(expected, out, sizeof(expected));
    }

    fx_delay_reset(delay);
    for (int i = 0; i < count; i += BLOCK) {
        fx_delay_process(delay, &in[i], &in[i], count - i < BLOCK ? count - i : BLOCK);
    }
    TEST_ASSERT_EQUAL_MEMORY(expected, in, sizeof(expected));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_bad_config_refused);
    RUN_TEST(test_repeats_by_hand);
    RUN_TEST(test_note_lengths);
    RUN_TEST(test_tempo_sets_the_time);
    RUN_TEST(test_bad_tempo_and_note_ignored);
    RUN_TEST(test_mix_ends_and_limits);
    RUN_TEST(test_feedback_limits);
    RUN_TEST(test_on_off_fades);
    RUN_TEST(test_mix_and_feedback_fade);
    RUN_TEST(test_records_while_off);
    RUN_TEST(test_tempo_change_glides);
    RUN_TEST(test_large_change_crossfades);
    RUN_TEST(test_crossfade_threshold);
    RUN_TEST(test_change_during_crossfade);
    RUN_TEST(test_off_during_crossfade);
    RUN_TEST(test_reset_stops_crossfade);
    RUN_TEST(test_output_is_limited);
    RUN_TEST(test_buffer_wraps);
    RUN_TEST(test_reset_forgets);
    RUN_TEST(test_block_size_and_in_place);
    return UNITY_END();
}
