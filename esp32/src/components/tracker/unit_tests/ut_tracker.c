/*

Unit tests for tracker.c: all the parts working together, through the public
functions only. They run on a computer, not the board. From esp32/:

  make ut_tracker

*/

#include "tracker.h"
#include "unity.h"
#include <math.h>

// The real settings
#define FRAME_SEC     (256.0f / 44100.0f)
#define UPDATE_FRAMES 64
#define CENTRE_AGE    430.0f // half of the 5 s tempogram window

static const tracker_config_t config = {
    .frame_sec = FRAME_SEC,
    .update_frames = UPDATE_FRAMES,
    .tempo_min_bpm = 60.0f,
    .tempo_max_bpm = 220.0f,
    .on_level = 20.0f,
};

static tracker_t *tracker;
static tracker_output_t out;

// A pretend band, and the tempogram listening to it
static struct {
    bool  playing;
    float bpm;
    float phase; // true beat phase, in cycles

    float meas_bpm;    // what the tempogram reports; 0 = the true tempo
    float meas_offset; // error in the phase it reports, in cycles
    int   late_frames; // how late it reports, less than UPDATE_FRAMES
} band;

// What happened during the last play call
static int beats;
static int locks;
static int measurements;

static uint32_t frame;
static tracker_measurement_t pending;

// Unity runs this before each test, so every test starts silent
void setUp(void)
{
    tracker = tracker_create(&config);
    TEST_ASSERT_NOT_NULL(tracker);
    band.playing = true;
    band.bpm = 100.0f;
    band.phase = 0.0f;
    band.meas_bpm = 0.0f;
    band.meas_offset = 0.0f;
    band.late_frames = 0;
    frame = 0;
}

void tearDown(void)
{
    tracker_destroy(tracker);
}

static void play_frame(void)
{
    // One novelty spike on each beat
    band.phase += band.bpm / 60.0f * FRAME_SEC;
    bool on_beat = band.phase >= 1.0f;
    if (on_beat) band.phase -= 1.0f;
    tracker_tick(tracker, band.playing && on_beat ? 6.0f : 0.0f, &out);

    // The tempogram measures every UPDATE_FRAMES, and reports late_frames later
    if (frame % UPDATE_FRAMES == 0) {
        pending.newest_frame = frame;
        pending.centre_age_frames = CENTRE_AGE;
        pending.centre_phase = band.phase + band.meas_offset - band.bpm / 60.0f * CENTRE_AGE * FRAME_SEC;
        pending.bpm = band.meas_bpm > 0.0f ? band.meas_bpm : band.bpm;
    }
    if (frame % UPDATE_FRAMES == (uint32_t)band.late_frames) {
        measurements++;
        if (tracker_update(tracker, &pending, &out)) locks++;
    }
    if (out.beat) beats++; // after the update, which must not lose a beat
    frame++;
}

static void play(float sec)
{
    beats = locks = measurements = 0;
    int frames = (int)roundf(sec / FRAME_SEC);
    for (int k = 0; k < frames; k++) play_frame();
}

static void play_updates(int updates)
{
    beats = locks = measurements = 0;
    for (int k = 0; k < updates * UPDATE_FRAMES; k++) play_frame();
}

// Plays until the tracker locks
static void play_until_locked(void)
{
    beats = locks = measurements = 0;
    for (int k = 0; k < 2000 && locks == 0; k++) play_frame();
    TEST_ASSERT_EQUAL_MESSAGE(1, locks, "never locked");
}

// How far the tracker is ahead of the band, -0.5 to 0.5 cycles
static float phase_ahead(void)
{
    float ahead = out.phase - band.phase;
    return ahead - roundf(ahead);
}

/*
  Overview:        Settings that cannot work are refused.
  In scope:        The checks in tracker_create
  Out of scope:    Running out of memory
  Stimulus:        One bad setting at a time
  Pass conditions: NULL each time
*/
static void test_bad_config_refused(void)
{
    tracker_config_t bad = config;
    bad.frame_sec = 0.0f;
    TEST_ASSERT_NULL(tracker_create(&bad));

    bad = config;
    bad.update_frames = 0;
    TEST_ASSERT_NULL(tracker_create(&bad));

    bad = config;
    bad.tempo_max_bpm = 50.0f; // below tempo_min_bpm
    TEST_ASSERT_NULL(tracker_create(&bad));

    bad = config;
    bad.update_frames = 1; // needs more rejects than there is room for
    TEST_ASSERT_NULL(tracker_create(&bad));
}

/*
  Overview:        With nobody playing there is no beat, whatever the tempogram says.
  In scope:        tracker_update while SILENT
  Out of scope:    Going silent after playing (test_stop_coasts_then_stops)
  Stimulus:        20 s of silence with steady 100 bpm measurements
  Pass conditions: SILENT, not active, no beats and no locks
*/
static void test_silence_never_locks(void)
{
    band.playing = false;
    play(20.0f);
    TEST_ASSERT_EQUAL(TRACKER_SILENT, out.state);
    TEST_ASSERT_FALSE(out.active);
    TEST_ASSERT_EQUAL(0, beats);
    TEST_ASSERT_EQUAL(0, locks);
}

/*
  Overview:        The first lock comes as soon as PLAYING starts, on the beat.
  In scope:        Collecting tempos during WARMUP, the lock, and out after it
  Out of scope:    Late measurements (test_late_measurement_locks_on_beat)
  Stimulus:        100 bpm with perfect measurements
  Pass conditions: No beat until PLAYING. Locks within 4 to 5 s of the start, at
                   100 bpm, within 0.01 cycles of the band
*/
static void test_first_lock(void)
{
    play_until_locked();
    TEST_ASSERT_EQUAL(0, beats);
    TEST_ASSERT_EQUAL(TRACKER_PLAYING, out.state);
    TEST_ASSERT_TRUE(out.active);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 100.0f, out.bpm);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.0f, phase_ahead());

    float sec = (float)frame * FRAME_SEC;
    TEST_ASSERT_TRUE_MESSAGE(sec > 4.0f && sec < 5.0f, "locked at the wrong time");
}

/*
  Overview:        No lock while the measured tempos disagree.
  In scope:        The agreement check of the first lock
  Out of scope:    Disagreeing tempos after a lock (test_rejects_must_be_in_a_row)
  Stimulus:        20 s at 100 bpm, measured as 100 and 120 in turn, then as 100
  Pass conditions: Not active for the first 20 s, then locks at 100 bpm
*/
static void test_no_lock_until_tempos_agree(void)
{
    for (int k = 0; k < 27; k++) {
        band.meas_bpm = 100.0f;
        play_updates(1);
        band.meas_bpm = 120.0f;
        play_updates(1);
        TEST_ASSERT_FALSE(out.active);
    }
    band.meas_bpm = 0.0f;
    play_until_locked();
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 100.0f, out.bpm);
}

/*
  Overview:        The phase is right even when measurements arrive late.
  In scope:        Moving the measured phase forward to the current frame
  Out of scope:    Results later than one update
  Stimulus:        Measurements that arrive 40 frames (232 ms) late
  Pass conditions: Locks within 0.01 cycles of the band. Ignoring the lateness
                   would put it 0.39 cycles behind
*/
static void test_late_measurement_locks_on_beat(void)
{
    band.late_frames = 40;
    play_until_locked();
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.0f, phase_ahead());
}

/*
  Overview:        A lock that was a little off is steered back onto the beat.
  In scope:        The loop filter, its direction, and spreading the correction
  Out of scope:    Errors over a quarter of a beat, which are rejected
  Stimulus:        A lock 0.1 cycles ahead of the band, then 40 s of playing
  Pass conditions: Ends within 0.02 cycles and 0.5 bpm, without another lock. No
                   frame moves the phase by more than 0.001 cycles extra; the
                   whole first correction is 0.015
*/
static void test_small_error_steered_out(void)
{
    band.meas_offset = 0.1f;
    play_until_locked();
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.1f, phase_ahead());

    int relocks = 0;
    float max_jump = 0.0f;
    for (int k = 0; k < 6890; k++) {
        float expected = out.phase + out.bpm / 60.0f * FRAME_SEC;
        locks = 0;
        play_frame();
        relocks += locks;
        float jump = out.phase - expected;
        max_jump = fmaxf(max_jump, fabsf(jump - roundf(jump)));
    }
    TEST_ASSERT_EQUAL(0, relocks);
    TEST_ASSERT_TRUE_MESSAGE(max_jump < 0.001f, "the phase jumped");
    TEST_ASSERT_FLOAT_WITHIN(0.02f, 0.0f, phase_ahead());
    TEST_ASSERT_FLOAT_WITHIN(0.5f, 100.0f, out.bpm);
}

/*
  Overview:        Every beat of the band gives exactly one beat out.
  In scope:        out.beat, including on the frames with an update
  Out of scope:    Beat timing inside a frame (ut_tracker_nco.c)
  Stimulus:        10 minutes of 100 bpm after the lock, so that several beats land
                   on a frame with an update
  Pass conditions: 1000 beats, give or take one at the ends
*/
static void test_beat_count(void)
{
    play_until_locked();
    play(600.0f);
    TEST_ASSERT_INT_WITHIN(1, 1000, beats);
}

/*
  Overview:        The same music counted differently does not change the tempo.
  In scope:        The ratio gate, for x2, x1/2, x3/2 and x2/3
  Out of scope:    Other wrong tempos (test_rejects_must_be_in_a_row)
  Stimulus:        15 s of each wrong measurement, while the band stays at 100 bpm
  Pass conditions: No lock, and still at 100 bpm
*/
static void test_multiples_ignored(void)
{
    const float wrong_bpm[] = {200.0f, 50.0f, 150.0f, 66.7f};
    play_until_locked();
    for (int k = 0; k < 4; k++) {
        band.meas_bpm = wrong_bpm[k];
        play(15.0f);
        TEST_ASSERT_EQUAL(0, locks);
        TEST_ASSERT_FLOAT_WITHIN(0.5f, 100.0f, out.bpm);
    }
}

/*
  Overview:        A real tempo change is followed, but only once it is certain.
  In scope:        The re-lock, and its timing
  Out of scope:    A slow drift, which the loop filter follows
  Stimulus:        100 bpm, then a sudden 130 bpm
  Pass conditions: Locks on the 10th measurement (3.5 s), at 130 bpm and within
                   0.01 cycles of the band
*/
static void test_tempo_change_relocks(void)
{
    play_until_locked();
    play(10.0f);
    band.bpm = 130.0f;
    play_until_locked();
    TEST_ASSERT_EQUAL(10, measurements);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 130.0f, out.bpm);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.0f, phase_ahead());
}

/*
  Overview:        A drum fill does not move the beat.
  In scope:        Holding on while our beat still lands on the hits
  Out of scope:    A real change to a nearby tempo (test_near_tempo_change_relocks)
  Stimulus:        15 s measured 6% too slow, then 15 s 8% too fast, while the band
                   stays at 100 bpm
  Pass conditions: No lock, still at 100 bpm, and within 0.02 cycles of the band
*/
static void test_fill_holds_the_beat(void)
{
    const float wrong_bpm[] = {94.0f, 108.0f};
    play_until_locked();
    play(10.0f);
    for (int k = 0; k < 2; k++) {
        band.meas_bpm = wrong_bpm[k];
        play(15.0f);
        TEST_ASSERT_EQUAL(0, locks);
        TEST_ASSERT_FLOAT_WITHIN(0.5f, 100.0f, out.bpm);
        TEST_ASSERT_FLOAT_WITHIN(0.02f, 0.0f, phase_ahead());
    }
}

/*
  Overview:        A real change to a nearby tempo is still followed.
  In scope:        Letting go once our beat no longer lands on the hits
  Out of scope:    A fill (test_fill_holds_the_beat)
  Stimulus:        100 bpm, then a sudden 107 bpm, and the same with 93 bpm
  Pass conditions: Within 1 bpm of the new tempo and 0.1 cycles of the band 15 s
                   after each change
*/
static void test_near_tempo_change_relocks(void)
{
    const float new_bpm[] = {107.0f, 93.0f};
    for (int k = 0; k < 2; k++) {
        band.bpm = 100.0f;
        tracker_reset(tracker);
        play_until_locked();
        play(10.0f);
        band.bpm = new_bpm[k];
        play(15.0f);
        TEST_ASSERT_FLOAT_WITHIN(1.0f, new_bpm[k], out.bpm);
        TEST_ASSERT_FLOAT_WITHIN(0.1f, 0.0f, phase_ahead());
    }
}

/*
  Overview:        Wrong tempos only count towards a re-lock when in a row.
  In scope:        An accepted measurement clearing the rejected ones
  Out of scope:    10 in a row (test_tempo_change_relocks)
  Stimulus:        9 measurements of 130, one correct one, then 9 more of 130,
                   while the band stays at 100 bpm
  Pass conditions: No lock, and still at 100 bpm
*/
static void test_rejects_must_be_in_a_row(void)
{
    play_until_locked();
    play(10.0f);
    int total = 0;
    band.meas_bpm = 130.0f;
    play_updates(9);
    total += locks;
    band.meas_bpm = 0.0f;
    play_updates(1);
    total += locks;
    band.meas_bpm = 130.0f;
    play_updates(9);
    total += locks;
    TEST_ASSERT_EQUAL(0, total);
    TEST_ASSERT_FLOAT_WITHIN(0.5f, 100.0f, out.bpm);
}

/*
  Overview:        When the band stops, the beat carries on for a while, then stops.
  In scope:        Coasting in COOLDOWN, stopping in SILENT, and locking again
  Out of scope:    The exact cooldown time (ut_tracker_enable_fsm.c)
  Stimulus:        A lock 0.1 cycles off, so there is an error left to correct.
                   3 s of playing, 10 s of silence, then 90 bpm
  Pass conditions: The tempo is exactly constant during COOLDOWN, there are beats
                   during it but none after it, and then it locks at 90 bpm
*/
static void test_stop_coasts_then_stops(void)
{
    band.meas_offset = 0.1f;
    play_until_locked();
    play(3.0f);

    band.playing = false;
    for (int k = 0; k < 1000 && out.state != TRACKER_COOLDOWN; k++) play_frame();
    TEST_ASSERT_EQUAL(TRACKER_COOLDOWN, out.state);

    float bpm = out.bpm;
    beats = 0;
    for (int k = 0; k < 1000 && out.state == TRACKER_COOLDOWN; k++) {
        TEST_ASSERT_TRUE(out.active);
        TEST_ASSERT_EQUAL_FLOAT(bpm, out.bpm);
        play_frame();
    }
    TEST_ASSERT_TRUE(beats >= 2);
    TEST_ASSERT_EQUAL(TRACKER_SILENT, out.state);
    TEST_ASSERT_FALSE(out.active);

    play(5.0f);
    TEST_ASSERT_EQUAL(0, beats);

    band.playing = true;
    band.bpm = 90.0f;
    band.meas_offset = 0.0f;
    play_until_locked();
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 90.0f, out.bpm);
}

/*
  Overview:        After a reset, the tracker finds a new beat, even at double the old tempo.
  In scope:        tracker_reset: letting go, no beats meanwhile, and a quick new lock
  Out of scope:    Forgetting what was played (tempogram_reset)
  Stimulus:        Locked at 100 bpm while the band plays 200, which is ignored as a multiple.
                   Then a reset
  Pass conditions: Not active right after it, but still PLAYING. Locks on the 4th measurement,
                   at 200 bpm
*/
static void test_reset(void)
{
    band.bpm = 200.0f;
    band.meas_bpm = 100.0f;
    play_until_locked();
    band.meas_bpm = 0.0f;
    play(10.0f);
    TEST_ASSERT_EQUAL(0, locks);
    TEST_ASSERT_FLOAT_WITHIN(1.0f, 100.0f, out.bpm);

    tracker_reset(tracker);
    play_frame();
    TEST_ASSERT_FALSE(out.active);
    TEST_ASSERT_EQUAL(TRACKER_PLAYING, out.state);
    play_until_locked();
    TEST_ASSERT_EQUAL(0, beats);
    TEST_ASSERT_TRUE(measurements <= 4);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 200.0f, out.bpm);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_bad_config_refused);
    RUN_TEST(test_silence_never_locks);
    RUN_TEST(test_first_lock);
    RUN_TEST(test_no_lock_until_tempos_agree);
    RUN_TEST(test_late_measurement_locks_on_beat);
    RUN_TEST(test_small_error_steered_out);
    RUN_TEST(test_beat_count);
    RUN_TEST(test_multiples_ignored);
    RUN_TEST(test_tempo_change_relocks);
    RUN_TEST(test_fill_holds_the_beat);
    RUN_TEST(test_near_tempo_change_relocks);
    RUN_TEST(test_rejects_must_be_in_a_row);
    RUN_TEST(test_stop_coasts_then_stops);
    RUN_TEST(test_reset);
    return UNITY_END();
}
