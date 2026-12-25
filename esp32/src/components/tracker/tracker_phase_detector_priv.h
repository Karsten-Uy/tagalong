#pragma once

/**
  Measures how far the NCO is from the beat of the music. Private to the
  tracker component.

  Compares the novelty with the NCO's phase on every frame, and averages over
  the last few beats (an I/Q detector). Change it only through the functions
  below.
*/
typedef struct {
    // Settings
    float a;             // low-pass coefficient, per frame
    int   settle_frames; // frames after a reset before the confidence counts

    // State
    float i, q;   // low-passed novelty * cos and sin of the NCO phase
    float level;  // low-passed novelty
    int   frames; // frames since the reset
} tracker_phase_detector_t;

/**
  Set up a phase detector with no history.

  @param pd         The phase detector
  @param frame_sec  Seconds per frame, above 0
  @param tau_sec    Averaging time, above 0; shorter reacts faster but is noisier
 */
void tracker_phase_detector_init(tracker_phase_detector_t *pd, float frame_sec, float tau_sec);

/**
  Forget the history. Call whenever the NCO locks or stops, because the history
  only makes sense for the old phase.
 */
void tracker_phase_detector_reset(tracker_phase_detector_t *pd);

/**
  Add one frame. Call after the NCO's tick, while the NCO is running.

  @param pd         The phase detector
  @param novelty    This frame's novelty value, 0 or above
  @param nco_phase  The NCO's phase at this frame, in cycles
 */
void tracker_phase_detector_process(tracker_phase_detector_t *pd, float novelty, float nco_phase);

/**
  Only meaningful when the confidence is high enough.

  @return Phase error in cycles, -0.5 to 0.5. Positive: the NCO is behind the music
 */
float tracker_phase_detector_get_error(const tracker_phase_detector_t *pd);

/**
  How clear the beat is, whatever the loudness.

  @return 0 (no clear beat) to 1 (all the novelty lands at one point of the
          beat). Always 0 until tau_sec has passed since the reset
 */
float tracker_phase_detector_get_confidence(const tracker_phase_detector_t *pd);
