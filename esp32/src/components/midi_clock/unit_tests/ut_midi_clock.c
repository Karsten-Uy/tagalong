/*

Unit tests for midi_clock.c, through the public functions only. They run on a
computer, not the board. From esp32/:

  make ut_midi_clock

*/

#include "midi_clock.h"
#include "unity.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define FRAME_SEC (256.0f / 44100.0f) // 5.8 ms
#define MAX_TICKS 4000
#define TIME_TOL  1e-5                 // s; a float phase is this exact

static midi_clock_t *midi;

// A made-up tracker: the beat that goes into the clock
static double phase;
static float  bpm;
static bool   active;

// Everything that came out
static midi_clock_output_t out;
static int    frame;                  // midi_clock_tick calls so far
static double tick_time[MAX_TICKS];   // when each tick is sent, in seconds from frame 0
static int    ticks, starts, stops;
static double beat_time[MAX_TICKS];   // when each beat really was
static int    beats;

// Unity runs this before each test, so every test starts with a new, stopped clock
void setUp(void)
{
    const midi_clock_config_t config = {.frame_sec = FRAME_SEC};
    midi = midi_clock_create(&config);
    TEST_ASSERT_NOT_NULL(midi);
    phase  = 0.0;
    bpm    = 120.0f;
    active = true;
    frame = ticks = starts = stops = beats = 0;
}

void tearDown(void) { midi_clock_destroy(midi); }

/**
  Check a time in seconds. Compares the difference, because Unity only has float here, and
  a float cannot hold a time of a few seconds exactly enough.
 */
static void check_time(double tolerance, double wanted, double got)
{
    TEST_ASSERT_FLOAT_WITHIN((float)tolerance, 0.0f, (float)(got - wanted));
}

/**
  Give the clock one frame, and note what it sends. out starts full of rubbish, as it
  could on the board.

  @param now     The beat phase at this frame
  @param beat    Whether a beat fell in it
 */
static void send_frame(double now, bool beat)
{
    const midi_clock_beat_t in = {.active = active, .beat = beat, .phase = (float)now, .bpm = active ? bpm : 0.0f};
    memset(&out, 0xFF, sizeof(out));
    midi_clock_tick(midi, &in, &out);

    TEST_ASSERT_TRUE(out.tick_count >= 0 && out.tick_count <= MIDI_CLOCK_MAX_TICKS);
    for (int i = 0; i < out.tick_count; i++) {
        TEST_ASSERT_TRUE(out.delay_sec[i] >= 0.0f && out.delay_sec[i] <= FRAME_SEC * 1.001f);
        TEST_ASSERT_LESS_THAN(MAX_TICKS, ticks);
        tick_time[ticks++] = frame * (double)FRAME_SEC + (double)out.delay_sec[i];
    }
    starts += out.start;
    stops  += out.stop;
    frame++;
}

/**
  Let the beat run on, at the tempo in bpm.

  @param seconds  For how long
 */
static void run(double seconds)
{
    int count = (int)lround(seconds / (double)FRAME_SEC);
    for (int i = 0; i < count; i++) {
        phase += (double)bpm / 60.0 * (double)FRAME_SEC;
        bool beat = phase >= 1.0;
        if (beat) {
            phase -= 1.0;
            beat_time[beats++] = frame * (double)FRAME_SEC - phase * 60.0 / (double)bpm;
        }
        send_frame(phase, beat);
    }
}

/**
  Check that tick 0, 24, 48, ... is on a beat, from one tick on. Ticks go out one frame
  after their real time.

  @param first_tick  A multiple of 24
  @param first_beat  The beat it belongs to
 */
static void check_on_beats(int first_tick, int first_beat)
{
    int checked = 0;
    for (int i = first_tick, b = first_beat; i < ticks && b < beats; i += 24, b++) {
        check_time(TIME_TOL, beat_time[b] + (double)FRAME_SEC, tick_time[i]);
        checked++;
    }
    TEST_ASSERT_GREATER_THAN(2, checked);
}

/*
  Overview:        midi_clock_create refuses a frame length that cannot work.
  In scope:        frame_sec at and below 0
  Out of scope:    Running out of memory
  Stimulus:        frame_sec = 0, then -1
  Pass conditions: NULL both times
*/
static void test_bad_config_refused(void)
{
    const float bad[] = {0.0f, -1.0f};
    for (int i = 0; i < 2; i++) {
        const midi_clock_config_t config = {.frame_sec = bad[i]};
        TEST_ASSERT_NULL(midi_clock_create(&config));
    }
}

/*
  Overview:        With no beat to follow, nothing is sent.
  In scope:        A clock that has never started, also after a relock
  Out of scope:    Stopping (test_stop_and_start_again)
  Stimulus:        2 s without a beat, a relock, and 1 s more
  Pass conditions: No ticks, no Start and no Stop
*/
static void test_nothing_without_a_beat(void)
{
    active = false;
    run(2.0);
    midi_clock_relock(midi, 0.9f);
    run(1.0);
    TEST_ASSERT_EQUAL(0, ticks);
    TEST_ASSERT_EQUAL(0, starts);
    TEST_ASSERT_EQUAL(0, stops);
}

/*
  Overview:        Start goes out at once, and the first tick on the next beat.
  In scope:        A beat that starts halfway, and one that starts in the frame of a beat
  Out of scope:    The ticks after the first one
  Stimulus:        120 bpm, starting at phase 0.4. Then a new clock whose first frame has a
                   beat in it
  Pass conditions: Start in the first frame. The first tick one frame after the beat, which is
                   in the first frame for the second clock
*/
static void test_start_then_first_tick_on_beat(void)
{
    phase = 0.4;
    run(0.02);
    TEST_ASSERT_EQUAL(1, starts);
    TEST_ASSERT_EQUAL(0, ticks);
    run(0.4);
    TEST_ASSERT_EQUAL(1, starts);
    TEST_ASSERT_GREATER_THAN(0, ticks);
    check_time(TIME_TOL, beat_time[0] + (double)FRAME_SEC, tick_time[0]);

    tearDown();
    setUp();
    send_frame(0.004, true);
    TEST_ASSERT_TRUE(out.start);
    TEST_ASSERT_EQUAL(1, out.tick_count);
}

/*
  Overview:        The delay of a tick, against numbers worked out by hand.
  In scope:        One tick in the middle of a beat, and tick 0
  Out of scope:    Late ticks, whose delay is limited to 0 (test_phase_corrections)
  Stimulus:        120 bpm, which is 2 beats per second. A beat, then the ticks up to 11, then
                   phase 0.505. Tick 12 is at 0.5, so it was 0.005 / 2 = 2.5 ms ago
  Pass conditions: 5.805 ms after a tick at its exact time, and 5.805 - 2.5 = 3.305 ms for
                   tick 12, within 1 us
*/
static void test_delay_by_hand(void)
{
    send_frame(0.99, false);
    send_frame(0.0, true);
    TEST_ASSERT_EQUAL(1, out.tick_count);
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, 0.005805f, out.delay_sec[0]);

    for (int tick = 1; tick < 12; tick++) send_frame((tick + 0.1) / 24.0, false);
    send_frame(0.505, false);
    TEST_ASSERT_EQUAL(1, out.tick_count);
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, 0.003305f, out.delay_sec[0]);
}

/*
  Overview:        24 even ticks per beat, at any tempo.
  In scope:        The slowest and fastest tempo of the tracker, and two in between
  Out of scope:    A tempo that changes
  Stimulus:        10 s each at 60, 93, 120 and 220 bpm
  Pass conditions: Every gap is 60 / bpm / 24 s, within 20 us, and every 24th tick is on a beat
*/
static void test_even_ticks(void)
{
    const float tempos[] = {60.0f, 93.0f, 120.0f, 220.0f};
    for (int t = 0; t < 4; t++) {
        tearDown();
        setUp();
        bpm = tempos[t];
        run(10.0);
        TEST_ASSERT_INT_WITHIN(24, (int)(10.0 * (double)bpm / 60.0 * 24.0) - 12, ticks);
        for (int i = 1; i < ticks; i++) {
            check_time(2e-5, 60.0 / (double)bpm / 24.0, tick_time[i] - tick_time[i - 1]);
        }
        check_on_beats(0, 0);
        TEST_ASSERT_EQUAL(1, starts);
    }
}

/*
  Overview:        The tracker nudges the phase, and no tick is lost or sent twice.
  In scope:        Nudges both ways, also right before and right after a beat
  Out of scope:    Jumps to another beat (the relock tests)
  Stimulus:        60 s at 137 bpm. Every 64 frames the phase moves by up to 0.02, forward or
                   back, which can take it below 0. No beat is sent for that
  Pass conditions: Ticks never go back in time, and there are 24 between every two beats:
                   the count right after a beat is 24 more than after the last one, within 1
*/
static void test_phase_corrections(void)
{
    bpm = 137.0f;
    srand(1);
    for (int i = 0; i < 160; i++) {
        run(64 * (double)FRAME_SEC);
        phase += 0.02 * (2.0 * rand() / RAND_MAX - 1.0);
        int expected = (int)floor((beats - 1 + phase) * 24.0) + 1;
        if (beats > 0) TEST_ASSERT_INT_WITHIN(1, expected, ticks);
    }
    TEST_ASSERT_GREATER_THAN(100, beats);
    for (int i = 1; i < ticks; i++) TEST_ASSERT_TRUE(tick_time[i] >= tick_time[i - 1]);
    TEST_ASSERT_EQUAL(1, starts);
}

/*
  Overview:        A nudge back over a tick does not send it again.
  In scope:        One tick, by hand
  Out of scope:    Many nudges (test_phase_corrections)
  Stimulus:        A beat, tick 1, back to just before tick 1, past it again, then tick 2
  Pass conditions: 1, 1, 0, 0 and 1 ticks
*/
static void test_no_tick_twice(void)
{
    const double phases[] = {0.001, 1.1 / 24, 0.9 / 24, 1.2 / 24, 2.1 / 24};
    const int    wanted[] = {1, 1, 0, 0, 1};
    for (int i = 0; i < 5; i++) {
        send_frame(phases[i], i == 0);
        TEST_ASSERT_EQUAL(wanted[i], out.tick_count);
    }
}

/*
  Overview:        If the beat arrives before tick 23 was sent, tick 23 still goes out.
  In scope:        The last tick of a beat and the first of the next in the same frame
  Out of scope:    More ticks than fit (test_too_many_for_one_frame)
  Stimulus:        Every tick up to 22, then a frame with a beat in it
  Pass conditions: 2 ticks in that frame, the first one not after the second
*/
static void test_last_tick_not_lost(void)
{
    send_frame(0.001, true);
    for (int tick = 1; tick <= 22; tick++) send_frame((tick + 0.1) / 24.0, false);
    TEST_ASSERT_EQUAL(23, ticks);
    send_frame(0.001, true);
    TEST_ASSERT_EQUAL(2, out.tick_count);
    TEST_ASSERT_TRUE(out.delay_sec[0] <= out.delay_sec[1]);
}

/*
  Overview:        More ticks due than fit in one frame: the rest go out in the next ones.
  In scope:        MIDI_CLOCK_MAX_TICKS
  Out of scope:    When this happens. A relock should prevent it
  Stimulus:        A beat, then phase 0.4 with no relock. Ticks 1 to 9 are then due
  Pass conditions: 4, 4, 1 and 0 ticks
*/
static void test_too_many_for_one_frame(void)
{
    send_frame(0.001, true);
    const int wanted[] = {4, 4, 1, 0};
    for (int i = 0; i < 4; i++) {
        send_frame(0.4, false);
        TEST_ASSERT_EQUAL(wanted[i], out.tick_count);
    }
}

/*
  Overview:        The phase jumps to a new beat. The count carries on, without a burst.
  In scope:        Jumps forward and back, and lining up with the new beat
  Out of scope:    The new tempo that usually comes with it
  Stimulus:        3 s at 120 bpm, a jump of +0.45 or -0.45 beats with a relock, then 3 s more
  Pass conditions: No gap shorter than normal, none longer than one beat and one tick, one
                   Start and no Stop. After the jump every 24th tick is on a beat again
*/
static void test_relock(void)
{
    const double from[] = {0.3, 0.7}, to[] = {0.75, 0.25};
    for (int j = 0; j < 2; j++) {
        tearDown();
        setUp();
        run(3.0);
        while (fabs(phase - from[j]) > 0.01) run((double)FRAME_SEC);
        phase = to[j];
        midi_clock_relock(midi, (float)phase);
        int beats_before = beats;
        run(3.0);

        double normal = 60.0 / 120.0 / 24.0;
        for (int i = 1; i < ticks; i++) {
            double gap = tick_time[i] - tick_time[i - 1];
            TEST_ASSERT_TRUE(gap > normal - 1e-4 && gap < 0.5 + normal);
        }
        // After the jump forward, the rest of this beat's ticks come in the next beat, so the
        // count is one beat behind from there on
        check_on_beats(24 * beats_before, beats_before + (to[j] > from[j]));
        TEST_ASSERT_EQUAL(1, starts);
        TEST_ASSERT_EQUAL(0, stops);
    }
}

/*
  Overview:        Stop is sent once, and the next section starts from beat 1 again.
  In scope:        Stop, silence, a relock while stopped, and a second Start
  Out of scope:    When the tracker stops
  Stimulus:        2 s at 120 bpm, 1 s without a beat with a relock in it, then 3 s at 90 bpm
                   from phase 0.6
  Pass conditions: 1 Stop and no ticks during the pause. A second Start, then a first tick on a
                   beat
*/
static void test_stop_and_start_again(void)
{
    run(2.0);
    active = false;
    int before = ticks;
    run(0.5);
    midi_clock_relock(midi, 0.99f);
    run(0.5);
    TEST_ASSERT_EQUAL(1, stops);
    TEST_ASSERT_EQUAL(before, ticks);

    active = true;
    bpm    = 90.0f;
    phase  = 0.6;
    beats  = 0;
    run(3.0);
    TEST_ASSERT_EQUAL(2, starts);
    TEST_ASSERT_EQUAL(1, stops);
    check_on_beats(before, 0);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_bad_config_refused);
    RUN_TEST(test_nothing_without_a_beat);
    RUN_TEST(test_start_then_first_tick_on_beat);
    RUN_TEST(test_delay_by_hand);
    RUN_TEST(test_even_ticks);
    RUN_TEST(test_phase_corrections);
    RUN_TEST(test_no_tick_twice);
    RUN_TEST(test_last_tick_not_lost);
    RUN_TEST(test_too_many_for_one_frame);
    RUN_TEST(test_relock);
    RUN_TEST(test_stop_and_start_again);
    return UNITY_END();
}
