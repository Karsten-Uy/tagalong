/*

Unit tests for tracker_phase_detector.c. They run on a computer, not the board.
From esp32/:

  make ut_tracker_phase_detector

*/

#include "tracker_phase_detector_priv.h"
#include "unity.h"
#include <stdbool.h>

#define FRAME_SEC  (256.0f / 44100.0f) // same as model/tempogram.ipynb
#define TAU_SEC    2.0f                // same as tracker_iq_tau
#define PHASE_STEP (100.0f / 60.0f * FRAME_SEC) // cycles per frame at 100 bpm
#define TEN_SEC    ((int)(10.0f / FRAME_SEC))

static tracker_phase_detector_t pd;
static float phase; // stands in for the NCO

// Unity runs this before each test, so every test starts with no history
void setUp(void)
{
    tracker_phase_detector_init(&pd, FRAME_SEC, TAU_SEC);
    phase = 0.0f;
}

void tearDown(void) {}

// Feed one spike of novelty per beat, on the first frame at or after beat_phase
static void feed_spikes(float beat_phase, float height, int frames)
{
    for (int k = 0; k < frames; k++) {
        float before = phase;
        phase += PHASE_STEP;
        bool spike = before < beat_phase && phase >= beat_phase;
        tracker_phase_detector_process(&pd, spike ? height : 0.0f, phase);
        if (phase >= 1.0f) phase -= 1.0f;
    }
}

static void feed_constant(float novelty, int frames)
{
    for (int k = 0; k < frames; k++) {
        phase += PHASE_STEP;
        if (phase >= 1.0f) phase -= 1.0f;
        tracker_phase_detector_process(&pd, novelty, phase);
    }
}

/*
  Overview:        The error is positive when the NCO is behind the music.
  In scope:        Sign and size of get_error, and a confident result
  Out of scope:    An NCO that is ahead (test_nco_ahead)
  Stimulus:        10 s of one spike per beat at NCO phase 0.9, 100 bpm
  Pass conditions: Error +0.1 within 0.01 (one frame), confidence above 0.99
*/
static void test_nco_behind(void)
{
    feed_spikes(0.9f, 1.0f, TEN_SEC);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 0.1f, tracker_phase_detector_get_error(&pd));
    TEST_ASSERT_TRUE(tracker_phase_detector_get_confidence(&pd) > 0.99f);
}

/*
  Overview:        The error is negative when the NCO is ahead of the music.
  In scope:        Sign and size of get_error, and a confident result
  Out of scope:    An NCO that is behind (test_nco_behind)
  Stimulus:        10 s of one spike per beat at NCO phase 0.1, 100 bpm
  Pass conditions: Error -0.1 within 0.01 (one frame), confidence above 0.99
*/
static void test_nco_ahead(void)
{
    feed_spikes(0.1f, 1.0f, TEN_SEC);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, -0.1f, tracker_phase_detector_get_error(&pd));
    TEST_ASSERT_TRUE(tracker_phase_detector_get_confidence(&pd) > 0.99f);
}

/*
  Overview:        Playing louder changes neither the error nor the confidence.
  In scope:        get_error and get_confidence at two loudness levels
  Out of scope:    Loudness that changes during a run
  Stimulus:        The same 10 s of spikes at heights 0.01 and 100
  Pass conditions: Both runs give the same error and confidence within 0.0001
*/
static void test_loudness_does_not_matter(void)
{
    feed_spikes(0.3f, 0.01f, TEN_SEC);
    float quiet_error = tracker_phase_detector_get_error(&pd);
    float quiet_confidence = tracker_phase_detector_get_confidence(&pd);

    setUp();
    feed_spikes(0.3f, 100.0f, TEN_SEC);
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, quiet_error, tracker_phase_detector_get_error(&pd));
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, quiet_confidence, tracker_phase_detector_get_confidence(&pd));
}

/*
  Overview:        Novelty with no beat in it gives a low confidence.
  In scope:        get_confidence for novelty spread evenly over the beat
  Out of scope:    The error, which means nothing here
  Stimulus:        10 s of constant novelty, 100 bpm
  Pass conditions: Confidence below 0.1 (the tracker needs 0.2 to use the error)
*/
static void test_no_beat(void)
{
    feed_constant(1.0f, TEN_SEC);
    TEST_ASSERT_TRUE(tracker_phase_detector_get_confidence(&pd) < 0.1f);
}

/*
  Overview:        Silence gives no confidence, and no divide by 0.
  In scope:        get_confidence and get_error with zero novelty
  Out of scope:    Silence after playing, which fades out over tau
  Stimulus:        10 s of zero novelty
  Pass conditions: Confidence and error are both exactly 0
*/
static void test_silence(void)
{
    feed_constant(0.0f, TEN_SEC);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, tracker_phase_detector_get_confidence(&pd));
    TEST_ASSERT_EQUAL_FLOAT(0.0f, tracker_phase_detector_get_error(&pd));
}

/*
  Overview:        The confidence stays 0 until enough has been heard.
  In scope:        The settling time after init
  Out of scope:    The settling time after a reset (test_reset_forgets)
  Stimulus:        A clear beat for one frame less than tau, then one more frame
  Pass conditions: Confidence is exactly 0, then above 0.99
*/
static void test_confidence_waits_to_settle(void)
{
    feed_spikes(0.9f, 1.0f, pd.settle_frames - 1);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, tracker_phase_detector_get_confidence(&pd));
    feed_spikes(0.9f, 1.0f, 1);
    TEST_ASSERT_TRUE(tracker_phase_detector_get_confidence(&pd) > 0.99f);
}

/*
  Overview:        Reset forgets the old beat completely.
  In scope:        reset, and the first result after it
  Out of scope:    How fast the detector follows a new beat without a reset
  Stimulus:        10 s of spikes at phase 0.9, reset, then tau of spikes at 0.3
  Pass conditions: Confidence 0 right after the reset, then error -0.3 within
                   0.01 and confidence above 0.99
*/
static void test_reset_forgets(void)
{
    feed_spikes(0.9f, 1.0f, TEN_SEC);
    tracker_phase_detector_reset(&pd);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, tracker_phase_detector_get_confidence(&pd));

    feed_spikes(0.3f, 1.0f, pd.settle_frames);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, -0.3f, tracker_phase_detector_get_error(&pd));
    TEST_ASSERT_TRUE(tracker_phase_detector_get_confidence(&pd) > 0.99f);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_nco_behind);
    RUN_TEST(test_nco_ahead);
    RUN_TEST(test_loudness_does_not_matter);
    RUN_TEST(test_no_beat);
    RUN_TEST(test_silence);
    RUN_TEST(test_confidence_waits_to_settle);
    RUN_TEST(test_reset_forgets);
    return UNITY_END();
}
