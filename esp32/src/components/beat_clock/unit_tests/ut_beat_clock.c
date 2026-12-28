/*

Unit tests for beat_clock.c, through the public functions only. They run on a
computer, not the board. From esp32/:

  make ut_beat_clock

*/

#include "beat_clock.h"
#include "unity.h"
#include <math.h>
#include <string.h>

#define FRAME_SEC (256.0f / 44100.0f) // 5.8 ms
#define PHASE_TOL 1e-5f

static beat_clock_t *beat_clock;

// What goes into the clock. Each test changes what it needs
static beat_clock_tracked_t  tracked;
static beat_clock_settings_t settings;

// What came out of the last frame
static beat_clock_output_t out;

// Unity runs this before each test, so every test starts with a new clock and no beat to
// follow. The three tempos are all different, so that using the wrong one shows
void setUp(void)
{
    const beat_clock_config_t config = {.frame_sec = FRAME_SEC};
    beat_clock = beat_clock_create(&config);
    TEST_ASSERT_NOT_NULL(beat_clock);
    tracked  = (beat_clock_tracked_t){.active = false, .phase = 0.77f, .bpm = 93.0f};
    settings = (beat_clock_settings_t){.held = false, .held_bpm = 140.0f, .start_bpm = 120.0f};
}

void tearDown(void) { beat_clock_destroy(beat_clock); }

// How far the beat moves in one frame
static float step(float bpm) { return bpm / 60.0f * FRAME_SEC; }

// One frame. out starts full of rubbish, as it could on the board
static void tick(void)
{
    memset(&out, 0xFF, sizeof(out));
    beat_clock_tick(beat_clock, &tracked, &settings, &out);
}

// One frame in which the tracker has a beat
static void tick_tracked(float phase, bool beat)
{
    tracked.active = true;
    tracked.phase  = phase;
    tracked.beat   = beat;
    tick();
}

static void check_out(bool following, bool beat, bool jumped, float phase, float bpm)
{
    TEST_ASSERT_EQUAL_MESSAGE(following, out.following, "following");
    TEST_ASSERT_EQUAL_MESSAGE(beat, out.beat, "beat");
    TEST_ASSERT_EQUAL_MESSAGE(jumped, out.jumped, "jumped");
    TEST_ASSERT_FLOAT_WITHIN_MESSAGE(PHASE_TOL, phase, out.phase, "phase");
    TEST_ASSERT_EQUAL_FLOAT_MESSAGE(bpm, out.bpm, "bpm");
}

/*
  Overview:        beat_clock_create refuses a frame length that cannot work.
  In scope:        frame_sec at and below 0
  Out of scope:    Running out of memory
  Stimulus:        frame_sec = 0, then -1
  Pass conditions: NULL both times
*/
static void test_bad_config_refused(void)
{
    const float bad[] = {0.0f, -1.0f};
    for (int i = 0; i < 2; i++) {
        const beat_clock_config_t config = {.frame_sec = bad[i]};
        TEST_ASSERT_NULL(beat_clock_create(&config));
    }
}

/*
  Overview:        With nothing to follow, the clock runs at the starting tempo.
  In scope:        The first frames, and that the tracker's old numbers are not used
  Out of scope:    Beats (test_beats_by_hand)
  Stimulus:        3 frames with no beat to follow
  Pass conditions: 120 bpm, and one step further each frame, starting from 0
*/
static void test_starting_tempo(void)
{
    for (int i = 1; i <= 3; i++) {
        tick();
        check_out(false, false, false, (float)i * step(120.0f), 120.0f);
    }
}

/*
  Overview:        A beat is reported in the frame in which the phase passes 1, and only there.
  In scope:        What is left over after 1 goes to the next beat
  Out of scope:    Long runs (test_keeps_time)
  Stimulus:        A tap at phase 0.98, then 3 frames at 120 bpm (0.01161 beats each)
  Pass conditions: 0.99161, then a beat with 0.00322, then 0.01483 without one
*/
static void test_beats_by_hand(void)
{
    settings.tap_count = 1;
    settings.tap_phase = 0.98f;
    tick();

    tick();
    check_out(false, false, false, 0.99161f, 120.0f);
    tick();
    check_out(false, true, false, 0.00322f, 120.0f);
    tick();
    check_out(false, false, false, 0.01483f, 120.0f);
}

/*
  Overview:        The clock keeps time over a long song.
  In scope:        Rounding errors that add up, at a tempo that does not fit the frames
  Out of scope:    How exact the board's own crystal is
  Stimulus:        10 minutes, held at 93.7 bpm
  Pass conditions: 937 beats, and at most 0.01 beats (6 ms) off at the end
*/
static void test_keeps_time(void)
{
    settings.held     = true;
    settings.held_bpm = 93.7f;

    const int frames = (int)lround(600.0 / (double)FRAME_SEC);
    int beats = 0;
    for (int i = 0; i < frames; i++) {
        tick();
        beats += out.beat;
    }
    const double wanted = frames * (double)FRAME_SEC * (double)93.7f / 60.0;
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.0f, (float)(beats + (double)out.phase - wanted));
}

/*
  Overview:        While following, the tracker's beat comes out unchanged.
  In scope:        The phase, the tempo and beats; also a phase just below 0
  Out of scope:    The first frame (test_taking_over_jumps)
  Stimulus:        A tracked beat at 93 bpm that passes 1, and is then corrected to below 0
  Pass conditions: Every frame the same as what went in, and no jumps
*/
static void test_following_copies(void)
{
    tick_tracked(0.5f, false);

    tick_tracked(0.99f, false);
    check_out(true, false, false, 0.99f, 93.0f);
    tick_tracked(0.002f, true);
    check_out(true, true, false, 0.002f, 93.0f);
    tick_tracked(-0.004f, false);
    check_out(true, false, false, -0.004f, 93.0f);
}

/*
  Overview:        The beat jumps when the tracker takes over from the clock's own beat.
  In scope:        From the starting tempo, and from a held one. Also when the tracker has a
                   beat in that same frame
  Out of scope:    What the MIDI clock does with a jump (ut_midi_clock)
  Stimulus:        The tracker finds a beat; then hold, and let go
  Pass conditions: One jump each time, without a beat, and none in the frame after
*/
static void test_taking_over_jumps(void)
{
    tick();
    tick_tracked(0.6f, false);
    check_out(true, false, true, 0.6f, 93.0f);
    tick_tracked(0.61f, false);
    check_out(true, false, false, 0.61f, 93.0f);

    settings.held = true;
    tick_tracked(0.62f, false);
    settings.held = false;
    tick_tracked(0.003f, true);
    check_out(true, false, true, 0.003f, 93.0f);
    tick_tracked(0.012f, false);
    check_out(true, false, false, 0.012f, 93.0f);
}

/*
  Overview:        Holding the tempo carries on from the tracked beat, with no jump.
  In scope:        That the tracker is ignored from then on
  Out of scope:    Choosing the held tempo, which is up to controls
  Stimulus:        Follow at phase 0.3, then hold at 140 bpm while the tracker's beat goes
                   somewhere else, and has a beat
  Pass conditions: One step of 140 bpm further each frame, from 0.3, and never a beat or a jump
*/
static void test_hold_carries_on(void)
{
    tick_tracked(0.2f, false);
    tick_tracked(0.3f, false);

    settings.held = true;
    for (int i = 1; i <= 3; i++) {
        tick_tracked(0.05f, true);
        check_out(false, false, false, 0.3f + (float)i * step(140.0f), 140.0f);
    }
}

/*
  Overview:        A hold while the phase is just below 0 does not repeat the beat.
  In scope:        The tracker's phase can dip below 0 right after a beat
  Out of scope:    The same while following, which is up to the tracker
  Stimulus:        A tracked beat, then a phase of -0.005, then hold
  Pass conditions: The phase goes up through 0, with no second beat
*/
static void test_hold_just_below_zero(void)
{
    tick_tracked(0.99f, false);
    tick_tracked(0.001f, true);
    tick_tracked(-0.005f, false);

    settings.held = true;
    tick();
    check_out(false, false, false, -0.005f + step(140.0f), 140.0f);
}

/*
  Overview:        When the tracker loses the beat, the clock carries on by itself.
  In scope:        The starting tempo is used, from the last tracked phase
  Out of scope:    Remembering the lost tempo as the starting one, which is up to controls
  Stimulus:        Follow at phase 0.4, then no beat
  Pass conditions: One step of 120 bpm further, with no jump
*/
static void test_lost_beat_carries_on(void)
{
    tick_tracked(0.3f, false);
    tick_tracked(0.4f, false);

    tracked.active = false;
    tick();
    check_out(false, false, false, 0.4f + step(120.0f), 120.0f);
}

/*
  Overview:        A tap puts the beat where the player says, once.
  In scope:        A tap on the beat (tap_phase 0), and one a little later than that (0.25)
  Out of scope:    Working out the tempo from the taps, which is up to controls
  Stimulus:        Held at 140 bpm, a tap, a few frames, and a second tap
  Pass conditions: Each tap gives one jump to its phase, without a beat. The frame after it
                   moves on from there
*/
static void test_tap_moves_beat(void)
{
    const float phases[] = {0.0f, 0.25f};

    settings.held = true;
    for (int i = 0; i < 2; i++) {
        for (int f = 0; f < 50; f++) tick();

        settings.tap_count++;
        settings.tap_phase = phases[i];
        tick();
        check_out(false, false, true, phases[i], 140.0f);
        tick();
        check_out(false, false, false, phases[i] + step(140.0f), 140.0f);
    }
}

/*
  Overview:        A tap while following is ignored, and not kept for later.
  In scope:        The next hold must carry on from the tracked beat
  Out of scope:    Whether controls ever sends this
  Stimulus:        A tap at phase 0 while following at 0.4, then hold
  Pass conditions: No jump in either frame, and the phase carries on from 0.4
*/
static void test_tap_while_following(void)
{
    tick_tracked(0.3f, false);

    settings.tap_count++;
    tick_tracked(0.4f, false);
    check_out(true, false, false, 0.4f, 93.0f);

    settings.held = true;
    tick();
    check_out(false, false, false, 0.4f + step(140.0f), 140.0f);
}

/*
  Overview:        A small correction from the tracker is passed on, and a beat is kept.
  In scope:        The phase, the tempo, and what beat_clock_tick already set in this frame
  Out of scope:    Jumps (test_correction_jump)
  Stimulus:        In a frame where the tracker took over, and in one with a beat, a correction
                   to another phase and tempo
  Pass conditions: The new phase and tempo; the jump and the beat stay as they were. A hold
                   carries on from the corrected phase
*/
static void test_small_correction(void)
{
    tick_tracked(0.5f, false); // took over: a jump
    tracked.phase = 0.52f;
    tracked.bpm   = 94.0f;
    beat_clock_correct(beat_clock, &tracked, false, &out);
    check_out(true, false, true, 0.52f, 94.0f);

    tick_tracked(0.01f, true); // a beat
    tracked.phase = 0.015f;
    tracked.bpm   = 95.0f;
    beat_clock_correct(beat_clock, &tracked, false, &out);
    check_out(true, true, false, 0.015f, 95.0f);

    settings.held = true;
    tick();
    check_out(false, false, false, 0.015f + step(140.0f), 140.0f);
}

/*
  Overview:        A correction to a new beat counts as a jump.
  In scope:        Also in a frame with a beat, because the two never come together
  Out of scope:    When the tracker decides to jump (ut_tracker_nco)
  Stimulus:        A frame with a beat, then a correction to phase 0.6 with jumped set
  Pass conditions: Phase 0.6 and a jump, without the beat. The next frame has no jump
*/
static void test_correction_jump(void)
{
    tick_tracked(0.99f, false);
    tick_tracked(0.01f, true);
    tracked.phase = 0.6f;
    beat_clock_correct(beat_clock, &tracked, true, &out);
    check_out(true, false, true, 0.6f, 93.0f);

    tick_tracked(0.61f, false);
    check_out(true, false, false, 0.61f, 93.0f);
}

/*
  Overview:        The tracker's corrections do not touch the clock's own beat.
  In scope:        The starting tempo, and a held one
  Out of scope:    Corrections while following (test_small_correction)
  Stimulus:        A correction with a jump, in both situations
  Pass conditions: The output stays the same, and the next frame is one normal step further
*/
static void test_correction_ignored(void)
{
    for (int held = 0; held < 2; held++) {
        settings.held = held;
        tick();
        const beat_clock_output_t before = out;

        tracked.phase = 0.6f;
        beat_clock_correct(beat_clock, &tracked, true, &out);
        check_out(false, before.beat, before.jumped, before.phase, before.bpm);

        tick();
        check_out(false, false, false, before.phase + step(before.bpm), before.bpm);
    }
}

/*
  Overview:        A change of tempo does not move the beat.
  In scope:        The BPM buttons, while held and with no beat
  Out of scope:    The limits of the buttons, which are up to controls
  Stimulus:        A few frames at one tempo, then another
  Pass conditions: The next frame is one step of the new tempo further, with no jump
*/
static void test_new_tempo_same_beat(void)
{
    tick();
    settings.start_bpm = 60.0f;
    tick();
    check_out(false, false, false, step(120.0f) + step(60.0f), 60.0f);

    settings.held = true;
    tick();
    settings.held_bpm = 200.0f;
    tick();
    check_out(false, false, false, step(120.0f) + step(60.0f) + step(140.0f) + step(200.0f), 200.0f);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_bad_config_refused);
    RUN_TEST(test_starting_tempo);
    RUN_TEST(test_beats_by_hand);
    RUN_TEST(test_keeps_time);
    RUN_TEST(test_following_copies);
    RUN_TEST(test_taking_over_jumps);
    RUN_TEST(test_hold_carries_on);
    RUN_TEST(test_hold_just_below_zero);
    RUN_TEST(test_lost_beat_carries_on);
    RUN_TEST(test_tap_moves_beat);
    RUN_TEST(test_tap_while_following);
    RUN_TEST(test_small_correction);
    RUN_TEST(test_correction_jump);
    RUN_TEST(test_correction_ignored);
    RUN_TEST(test_new_tempo_same_beat);
    return UNITY_END();
}
