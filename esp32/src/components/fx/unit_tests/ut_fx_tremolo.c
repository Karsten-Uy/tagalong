/*

Unit tests for fx_tremolo.c, through the public functions only. They run on a
computer, not the board. From esp32/:

  make ut_fx_tremolo

*/

#include "fx_tremolo.h"
#include "unity.h"
#include <math.h>
#include <stdlib.h>

#define SAMPLE_RATE_HZ 44100
#define BLOCK          128
#define BEAT_120       22050 // samples in one beat at 120 bpm
#define SMOOTH_SEC     0.005
#define SETTLED        2205  // 10 times SMOOTH_SEC: any fade is over by then
#define MAX_STEP       0.005f // most the volume can move in one sample: 1 / (5 ms in samples)
#define PI_D           3.14159265358979

static const fx_tremolo_config_t config = {.sample_rate_hz = SAMPLE_RATE_HZ};
static const float note_beats[FX_NOTE_COUNT] = {4.0f, 2.0f, 1.0f, 0.75f, 0.5f, 1.0f / 3.0f, 0.25f};

static fx_tremolo_t *tremolo;

// Unity runs this before each test, so every test starts with a new tremolo, on a beat.
// The note is set here, so that a new TREMOLO_DEFAULT_NOTE breaks no test
void setUp(void)
{
    tremolo = fx_tremolo_create(&config);
    TEST_ASSERT_NOT_NULL(tremolo);
    fx_tremolo_set_note(tremolo, FX_NOTE_QUARTER);
}

void tearDown(void)
{
    free(tremolo); // one block of memory, from calloc
}

// One sample of the volume: with an input of 1, the output is the volume
static float next_gain(void)
{
    const float one = 1.0f;
    float gain;
    fx_tremolo_process(tremolo, &one, &gain, 1);
    return gain;
}

// Moves on by this many samples, and returns the last volume
static float skip(int samples)
{
    static float block[BLOCK];
    float last = 0.0f;
    while (samples > 0) {
        int count = samples < BLOCK ? samples : BLOCK;
        for (int i = 0; i < count; i++) block[i] = 1.0f;
        fx_tremolo_process(tremolo, block, block, count);
        last = block[count - 1];
        samples -= count;
    }
    return last;
}

// The volume at a position in beats, worked out by hand once any fade is over. The
// 5 ms smoothing makes the cosine a little later and a little shallower
static float expected_gain(double beat, float bpm, fx_note_t note, float depth)
{
    double pulses_per_sec = bpm / 60.0 / note_beats[note];
    double lag = 2.0 * PI_D * pulses_per_sec * SMOOTH_SEC;
    double angle = 2.0 * PI_D * beat / note_beats[note] - atan(lag);
    return (float)(1.0 - depth / 2.0 + depth / 2.0 * cos(angle) / sqrt(1.0 + lag * lag));
}

// Runs this many beats, and checks every sample against expected_gain. Starts at
// start_beat, and lets the first SETTLED samples differ
static void check_pulse(double start_beat, double beats, float bpm, fx_note_t note, float depth)
{
    static float block[BLOCK];
    double beats_per_sample = bpm / 60.0 / SAMPLE_RATE_HZ;
    int total = (int)(beats / beats_per_sample);
    float worst = 0.0f;
    for (int i = 0; i < total; i += BLOCK) {
        for (int k = 0; k < BLOCK; k++) block[k] = 1.0f;
        fx_tremolo_process(tremolo, block, block, BLOCK);
        for (int k = 0; k < BLOCK; k++) {
            if (i + k < SETTLED) continue;
            float expected = expected_gain(start_beat + (i + k) * beats_per_sample, bpm, note, depth);
            float error = fabsf(block[k] - expected);
            if (!(error <= worst)) worst = error; // not fmaxf, which would ignore a NaN
        }
    }
    TEST_ASSERT_FLOAT_WITHIN(0.002f, 0.0f, worst);
}

/*
  Overview:        Settings that cannot work are refused.
  In scope:        The check in fx_tremolo_create
  Out of scope:    Running out of memory
  Stimulus:        A sample rate of 0 and below
  Pass conditions: NULL each time
*/
static void test_bad_config_refused(void)
{
    const fx_tremolo_config_t zero = {.sample_rate_hz = 0};
    const fx_tremolo_config_t negative = {.sample_rate_hz = -44100};
    TEST_ASSERT_NULL(fx_tremolo_create(&zero));
    TEST_ASSERT_NULL(fx_tremolo_create(&negative));
}

/*
  Overview:        A new tremolo pulses once per beat, down to half volume.
  In scope:        The starting settings except the note, and the starting volume
  Out of scope:    Other settings
  Stimulus:        4 beats at 120 bpm, straight after fx_tremolo_create
  Pass conditions: Full volume on the first sample. 0.5 halfway between beats and 1 on
                   them, both 5 ms late because of the smoothing. The cosine in between,
                   within 0.002
*/
static void test_pulse_by_hand(void)
{
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, 1.0f, next_gain());
    TEST_ASSERT_FLOAT_WITHIN(0.002f, 0.5f, skip(BEAT_120 / 2 + 220 - 1));
    TEST_ASSERT_FLOAT_WITHIN(0.002f, 1.0f, skip(BEAT_120 / 2));

    fx_tremolo_reset(tremolo);
    check_pulse(0.0, 4.0, 120.0f, FX_NOTE_QUARTER, 0.5f);
}

/*
  Overview:        Every note gives the right pulse, and the pulse never jumps.
  In scope:        The table of note lengths, and the beat position starting again at 12
  Out of scope:    Changing note while playing (test_changes_do_not_click)
  Stimulus:        26 beats of each note at 120 bpm, which is twice past 12
  Pass conditions: The cosine worked out by hand, within 0.002 throughout
*/
static void test_note_lengths(void)
{
    for (int note = 0; note < FX_NOTE_COUNT; note++) {
        fx_tremolo_set_note(tremolo, (fx_note_t)note);
        fx_tremolo_reset(tremolo);
        check_pulse(0.0, 26.0, 120.0f, (fx_note_t)note, 0.5f);
    }
}

/*
  Overview:        The tempo sets the speed, and a tempo or note that makes no sense is ignored.
  In scope:        set_bpm, and the checks in set_bpm and set_note
  Out of scope:    Notes that make sense (test_note_lengths)
  Stimulus:        60 and 220 bpm, the ends of what the tracker gives. Then 0 bpm, -5 bpm
                   and notes just outside the list, after an eighth note
  Pass conditions: The cosine for that tempo, and still the same after the bad ones
*/
static void test_tempo(void)
{
    fx_tremolo_set_bpm(tremolo, 60.0f);
    check_pulse(0.0, 4.0, 60.0f, FX_NOTE_QUARTER, 0.5f);

    fx_tremolo_set_bpm(tremolo, 220.0f);
    fx_tremolo_set_note(tremolo, FX_NOTE_EIGHTH);
    fx_tremolo_set_bpm(tremolo, 0.0f);
    fx_tremolo_set_bpm(tremolo, -5.0f);
    fx_tremolo_set_note(tremolo, FX_NOTE_COUNT);
    fx_tremolo_set_note(tremolo, (fx_note_t)-1);
    fx_tremolo_reset(tremolo);
    check_pulse(0.0, 8.0, 220.0f, FX_NOTE_EIGHTH, 0.5f);
}

/*
  Overview:        The depth goes from no effect to silence between pulses.
  In scope:        Both ends of the depth, and its limits
  Out of scope:    Half depth (test_pulse_by_hand)
  Stimulus:        A depth of -1 (limited to 0) and of 5 (limited to 1)
  Pass conditions: Exactly 1 throughout; then the cosine for a depth of 1
*/
static void test_depth_ends_and_limits(void)
{
    fx_tremolo_set_depth(tremolo, -1.0f);
    for (int i = 0; i < BEAT_120; i++) TEST_ASSERT_TRUE(next_gain() == 1.0f);

    fx_tremolo_set_depth(tremolo, 5.0f);
    fx_tremolo_reset(tremolo);
    check_pulse(0.0, 4.0, 120.0f, FX_NOTE_QUARTER, 1.0f);
}

/*
  Overview:        A phase lines the pulse up with the beat.
  In scope:        set_phase in the middle of a beat, below 0 and above 1
  Out of scope:    Which way it goes (test_phase_takes_the_short_way)
  Stimulus:        After 1.3 beats, phases of 0, 0.4, -0.05 (the tracker can give this)
                   and 3.4
  Pass conditions: The cosine as if it had always been at that phase
*/
static void test_phase_lines_up(void)
{
    const float phases[] = {0.0f, 0.4f, -0.05f, 3.4f};
    for (int k = 0; k < 4; k++) {
        fx_tremolo_reset(tremolo);
        skip((int)(1.3 * BEAT_120));
        fx_tremolo_set_phase(tremolo, phases[k]);
        check_pulse(phases[k], 3.0, 120.0f, FX_NOTE_QUARTER, 0.5f);
    }
}

/*
  Overview:        Lining up goes to the nearest beat, not always forward.
  In scope:        The direction, and going back past 0
  Out of scope:    Phases inside a beat (test_phase_lines_up)
  Stimulus:        A half note, so that odd and even beats sound different. A phase of 0
                   when a little after beat 3 and a little before it, and a phase of 0.95 at the
                   very start, which is before beat 0
  Pass conditions: The cosine from beat 3 both times, and from beat -0.05
*/
static void test_phase_takes_the_short_way(void)
{
    fx_tremolo_set_note(tremolo, FX_NOTE_HALF);
    const double starts[] = {3.1, 2.9};
    for (int k = 0; k < 2; k++) {
        fx_tremolo_reset(tremolo);
        skip((int)(starts[k] * BEAT_120));
        fx_tremolo_set_phase(tremolo, 0.0f);
        check_pulse(3.0, 4.0, 120.0f, FX_NOTE_HALF, 0.5f);
    }

    fx_tremolo_reset(tremolo);
    fx_tremolo_set_phase(tremolo, 0.95f);
    check_pulse(-0.05, 4.0, 120.0f, FX_NOTE_HALF, 0.5f);
}

/*
  Overview:        Turning it off fades to the untouched input, and it keeps time meanwhile.
  In scope:        set_enabled both ways, and the speed of the fade
  Out of scope:    Other changes (test_changes_do_not_click)
  Stimulus:        Full depth. Off when it is at its quietest, for 1.5 beats, then on again
  Pass conditions: 63% of the way after 5 ms, then 1 within 0.0001. After it is back on, the
                   cosine as if it had never been off
*/
static void test_off_and_on(void)
{
    fx_tremolo_set_depth(tremolo, 1.0f);
    float quiet = skip(BEAT_120 / 2);
    TEST_ASSERT_TRUE(quiet < 0.01f);

    fx_tremolo_set_enabled(tremolo, false);
    float after_5_ms = skip(220);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, quiet + (1.0f - quiet) * 0.632f, after_5_ms);
    TEST_ASSERT_FLOAT_WITHIN(0.0001f, 1.0f, skip(BEAT_120 * 3 / 2 - 220));

    fx_tremolo_set_enabled(tremolo, true);
    check_pulse(2.0, 3.0, 120.0f, FX_NOTE_QUARTER, 1.0f);
}

/*
  Overview:        No change of settings can click.
  In scope:        Smoothing of the volume, for every setting
  Out of scope:    Sound that clicks by itself
  Stimulus:        Full depth. Every 0.37 beats another change: phase, off, on, note, depth,
                   tempo
  Pass conditions: The volume never moves by more than 0.005 from one sample to the next
*/
static void test_changes_do_not_click(void)
{
    fx_tremolo_set_depth(tremolo, 1.0f);
    float last = next_gain();
    for (int change = 0; change < 30; change++) {
        switch (change % 6) {
        case 0: fx_tremolo_set_phase(tremolo, (float)change * 0.41f); break;
        case 1: fx_tremolo_set_enabled(tremolo, false); break;
        case 2: fx_tremolo_set_enabled(tremolo, true); break;
        case 3: fx_tremolo_set_note(tremolo, (fx_note_t)(change / 6)); break;
        case 4: fx_tremolo_set_depth(tremolo, change % 12 == 4 ? 0.2f : 1.0f); break;
        case 5: fx_tremolo_set_bpm(tremolo, change % 12 == 5 ? 200.0f : 90.0f); break;
        }
        for (int i = 0; i < (int)(0.37 * BEAT_120); i++) {
            float gain = next_gain();
            TEST_ASSERT_FLOAT_WITHIN(MAX_STEP, last, gain);
            last = gain;
        }
    }
}

/*
  Overview:        It stays on the beat by itself, for longer than the tracker needs it to.
  In scope:        Rounding of the beat position, which is a float
  Out of scope:    A tempo that is wrong, which is up to the tracker
  Stimulus:        About 30 s at 60, 97, 120 and 220 bpm in blocks of 128, with no set_phase.
                   The tracker gives a new phase every 5.8 ms while it has a beat
  Pass conditions: Less than 2 ms away from where it should be. Checked where the volume
                   changes fastest, a quarter of the way through a pulse
*/
static void test_no_drift(void)
{
    const float tempos[] = {60.0f, 97.0f, 120.0f, 220.0f};
    fx_tremolo_set_depth(tremolo, 1.0f);
    for (int k = 0; k < 4; k++) {
        double beats_per_sample = tempos[k] / 60.0 / SAMPLE_RATE_HZ;
        double limit = 0.002 * tempos[k] / 60.0; // 2 ms in beats
        int samples = (int)((floor(tempos[k] / 2.0) + 0.25) / beats_per_sample);
        fx_tremolo_set_bpm(tremolo, tempos[k]);
        fx_tremolo_reset(tremolo);

        float  gain = skip(samples);
        double beat = (samples - 1) * beats_per_sample;
        TEST_ASSERT_TRUE(gain < expected_gain(beat - limit, tempos[k], FX_NOTE_QUARTER, 1.0f));
        TEST_ASSERT_TRUE(gain > expected_gain(beat + limit, tempos[k], FX_NOTE_QUARTER, 1.0f));
    }
}

/*
  Overview:        A reset starts on a beat again, and keeps the settings.
  In scope:        fx_tremolo_reset
  Out of scope:    The starting settings (test_pulse_by_hand)
  Stimulus:        Settings that are all different from the starting ones, 2.6 beats, a reset
  Pass conditions: Full volume on the first sample, then the cosine for those settings
*/
static void test_reset_keeps_settings(void)
{
    fx_tremolo_set_bpm(tremolo, 90.0f);
    fx_tremolo_set_note(tremolo, FX_NOTE_DOTTED_EIGHTH);
    fx_tremolo_set_depth(tremolo, 0.8f);
    skip((int)(2.6 * BEAT_120));

    fx_tremolo_reset(tremolo);
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, 1.0f, next_gain());
    fx_tremolo_reset(tremolo);
    check_pulse(0.0, 6.0, 90.0f, FX_NOTE_DOTTED_EIGHTH, 0.8f);
}

/*
  Overview:        The sound is the input times the volume, whatever the block size.
  In scope:        Any num_samples, and in and out being the same array
  Out of scope:    Settings that change in the middle of a block
  Stimulus:        A 440 Hz note in blocks of 128, then in blocks of 1 and of 1000, and then
                   in place. And the volume alone, from an input of 1
  Pass conditions: The note times the volume, within 1e-5. Within 1e-3 for blocks of 1, where
                   the position is rounded on every sample. Exactly the same in place
*/
static void test_block_size_and_in_place(void)
{
    enum { COUNT = 2 * BEAT_120 };
    static float in[COUNT], gain[COUNT], out[COUNT];
    for (int i = 0; i < COUNT; i++) in[i] = 0.5f * sinf(6.28318531f * fmodf((float)i * 440.0f / SAMPLE_RATE_HZ, 1.0f));

    for (int i = 0; i < COUNT; i++) gain[i] = 1.0f;
    fx_tremolo_process(tremolo, gain, gain, COUNT);

    const int blocks[] = {1, 1000, BLOCK};
    for (int b = 0; b < 3; b++) {
        float limit = blocks[b] == 1 ? 1e-3f : 1e-5f;
        fx_tremolo_reset(tremolo);
        for (int i = 0; i < COUNT; i += blocks[b]) {
            fx_tremolo_process(tremolo, &in[i], &out[i], COUNT - i < blocks[b] ? COUNT - i : blocks[b]);
        }
        for (int i = 0; i < COUNT; i++) TEST_ASSERT_FLOAT_WITHIN(limit, in[i] * gain[i], out[i]);
    }

    fx_tremolo_reset(tremolo);
    for (int i = 0; i < COUNT; i += BLOCK) {
        fx_tremolo_process(tremolo, &in[i], &in[i], COUNT - i < BLOCK ? COUNT - i : BLOCK);
    }
    TEST_ASSERT_EQUAL_MEMORY(out, in, sizeof(in));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_bad_config_refused);
    RUN_TEST(test_pulse_by_hand);
    RUN_TEST(test_note_lengths);
    RUN_TEST(test_tempo);
    RUN_TEST(test_depth_ends_and_limits);
    RUN_TEST(test_phase_lines_up);
    RUN_TEST(test_phase_takes_the_short_way);
    RUN_TEST(test_off_and_on);
    RUN_TEST(test_changes_do_not_click);
    RUN_TEST(test_no_drift);
    RUN_TEST(test_reset_keeps_settings);
    RUN_TEST(test_block_size_and_in_place);
    return UNITY_END();
}
