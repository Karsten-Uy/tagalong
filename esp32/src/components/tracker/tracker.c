#include "tracker.h"
#include "tracker_enable_fsm_priv.h"
#include "tracker_energy_priv.h"
#include "tracker_nco_priv.h"
#include "tracker_phase_detector_priv.h"
#include "tracker_priv.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

// What is inside a tracker_t. Defined here and not in tracker.h, so that other
// components can only hold a pointer to a tracker, and the _priv.h files stay private.
struct tracker {
    // Settings
    float frame_sec;
    float update_sec;    // time between measurements
    int   update_frames;
    int   relock_count;  // rejects in a row before a re-lock

    // Parts
    tracker_enable_fsm_t     enable_fsm;
    tracker_energy_t         energy;
    tracker_nco_t            nco;
    tracker_phase_detector_t phase_detector;

    // State
    uint32_t frames;     // tracker_tick calls so far; the current frame is frames - 1
    float    corr_step;  // phase correction still to apply, per frame
    int      corr_left;  // and for how many more frames

    float recent_bpm[LOCK_COUNT]; // measured tempos while not locked
    int   recent_count;
    float reject_bpm[RELOCK_MAX_COUNT]; // measured tempos rejected in a row
    int   reject_count;
};

typedef enum {
    GATE_ACCEPT, // use it to correct the phase and tempo
    GATE_IGNORE, // coast: a multiple of our tempo, no clear beat, or a fill
    GATE_REJECT, // coast, but remember its tempo
    GATE_RELOCK, // the rejects agree: jump to their tempo
} tracker_gate_t;

// Gate ratio's defined once at initialization to NOT be allocated in the audio path
static const float gate_ratios[] = GATE_RATIOS;

// ---- Helpers ----------------------------------------------------------------

/**
  Add a tempo to the end of a history. Once it is full, the oldest one drops out.

  @param history  Tempos in bpm, oldest first; room for at least max
  @param count    How many tempos the history holds; goes up by 1 until it reaches max
  @param max      Most tempos to keep, at least 1
  @param bpm      The tempo to add
 */
static void tracker_push_bpm(float *history, int *count, int max, float bpm)
{
    if (*count < max) {
        history[*count] = bpm;
        (*count)++;
    } else {
        // Full: move everything down one place, which drops the oldest
        for (int i = 1; i < max; i++) history[i - 1] = history[i];
        history[max - 1] = bpm;
    }
}

/**
  Check whether a history of tempos agrees on one tempo.

  @param history  Tempos in bpm, in any order; not changed
  @param count    How many tempos, 1 to RELOCK_MAX_COUNT
  @param tol      Furthest any tempo may be from the median, as a fraction of it
  @param median   Set to the median in bpm, but only when they agree
  @return true if every tempo is close enough to the median
 */
static bool tracker_tempos_agree(const float *history, int count, float tol, float *median)
{
    // Sort a copy, so that the history stays in time order
    float sorted[RELOCK_MAX_COUNT];
    memcpy(sorted, history, (size_t)count * sizeof(sorted[0]));
    for (int i = 1; i < count; i++) {
        float key = sorted[i];
        int j = i - 1;
        while (j >= 0 && sorted[j] > key) {
            sorted[j + 1] = sorted[j];
            j--;
        }
        sorted[j + 1] = key;
    }

    // The middle tempo, or the average of the middle two for an even count
    float mid = sorted[count / 2];
    if (count % 2 == 0) mid = (sorted[count / 2 - 1] + mid) / 2.0f;

    // Sorted, so only the two ends can be too far away
    if (mid - sorted[0] > tol * mid || sorted[count - 1] - mid > tol * mid) return false;
    *median = mid;
    return true;
}

/**
  Work out where the beat is now. A measurement gives the phase at the centre of
  its window, seconds ago, so move that forward to the current frame.

  @param tracker  The tracker
  @param meas     The measurement
  @param bpm      Tempo to move forward at
  @return Beat phase at the current frame, in cycles; not wrapped to 0 to 1
 */
static float tracker_project_phase(const tracker_t *tracker, const tracker_measurement_t *meas, float bpm)
{
    float phase_centre  = meas->centre_phase;
    uint32_t late       = (tracker->frames - 1) - meas->newest_frame;   // frames since the measurement was taken
    float    dt         = ((float)late + meas->centre_age_frames) * tracker->frame_sec;

    return phase_centre + bpm / 60.0f * dt;
}

/**
  Stop the beat and forget everything about it, ready for the next first lock.
  Safe to call when already stopped.

  @param tracker  The tracker
 */
static void tracker_unlock(tracker_t *tracker)
{
    tracker_nco_reset(&tracker->nco);
    tracker_phase_detector_reset(&tracker->phase_detector);
    tracker->corr_left = 0;
    tracker->recent_count = 0;
    tracker->reject_count = 0;
}

/**
  Jump to the beat of a measurement and start following it. Used for the first
  lock and for every re-lock. Forgets the phase history, both tempo histories and
  any correction still being applied, because they belong to the old beat.

  @param tracker  The tracker
  @param meas     The measurement that gives the phase
  @param bpm      The agreed tempo; used instead of the measurement's own
 */
static void tracker_lock_to(tracker_t *tracker, const tracker_measurement_t *meas, float bpm)
{
    tracker_unlock(tracker);
    tracker_nco_lock(&tracker->nco, tracker_project_phase(tracker, meas, bpm), bpm);
}

/**
  Decide whether a measurement may steer the beat clock. Call only while the
  beat clock is running and the state is TRACKER_PLAYING. Also keeps the history
  of rejected tempos up to date.

  @param tracker     The tracker
  @param meas_bpm    The measured tempo
  @param error       Phase error in cycles, from the phase detector
  @param confidence  Confidence in that error, 0 to 1
  @param relock_bpm  Set to the tempo to jump to, but only on GATE_RELOCK
  @return What to do with the measurement
 */
static tracker_gate_t tracker_check_gates(tracker_t *tracker, float meas_bpm, float error, float confidence,
                          float *relock_bpm)
{
    float ratio = meas_bpm / tracker->nco.bpm;

    // Checks to see if the measured tempo is the same music counted differently, like
    // halftime or double time. If it is ignore
    for (size_t i = 0; i < sizeof(gate_ratios) / sizeof(gate_ratios[0]); i++) {
        if (fabsf(ratio / gate_ratios[i] - 1.0f) <= GATE_RATIO_TOL) return GATE_IGNORE;
    }

    bool tempo_ok = fabsf(ratio - 1.0f) <= GATE_TEMPO_FRAC;

    // If low confidence, ignore
    if (tempo_ok && confidence < PD_CONFIDENCE_MIN) {
        return GATE_IGNORE;
    }

    // if within phase, accept
    if (tempo_ok && fabsf(error) <= GATE_PHASE_CYCLES) {
        tracker->reject_count = 0;
        return GATE_ACCEPT;
    }

    // A tempo near ours, but our beat still lands on the hits: a fill, not a new tempo.
    // After a real change our beat drifts off the hits, and this stops applying
    bool tempo_near = fabsf(ratio - 1.0f) <= HOLD_TEMPO_FRAC;
    if (tempo_near && confidence >= PD_CONFIDENCE_MIN && fabsf(error) <= HOLD_PHASE_CYCLES) {
        tracker->reject_count = 0;
        return GATE_IGNORE;
    }

    // If it got here, the measurement disagrees with the beat clock, so remember its tempo
    tracker_push_bpm(tracker->reject_bpm, &tracker->reject_count, tracker->relock_count, meas_bpm);

    // Enough rejects in a row that agree with each other: the music really has changed
    if (tracker->reject_count == tracker->relock_count &&
        tracker_tempos_agree(tracker->reject_bpm, tracker->reject_count, RELOCK_TOL, relock_bpm)) {
        return GATE_RELOCK;
    }
    return GATE_REJECT;
}

/**
  The loop filter: steer the beat clock towards the music. Nudges the tempo at
  once, and sets up a phase correction for tracker_tick to spread over the frames
  until the next measurement.

  @param tracker  The tracker
  @param error    Phase error in cycles; positive when the beat clock is behind
 */
static void tracker_apply_correction(tracker_t *tracker, float error)
{
    tracker->corr_step = LF_ALPHA * error / tracker->update_frames;
    tracker->corr_left = tracker->update_frames;
    tracker_nco_adjust_bpm(&tracker->nco, 60.0f * LF_BETA * error / tracker->update_sec);
}

// ---- Public functions -------------------------------------------------------

tracker_t *tracker_create(const tracker_config_t *config)
{
    // Sanity Checks
    if (config->frame_sec <= 0.0f || config->update_frames < 1) return NULL;
    if (config->tempo_min_bpm <= 0.0f || config->tempo_max_bpm < config->tempo_min_bpm) return NULL;

    // Lengths in updates and frames. Each must fit its fixed-size array
    float update_sec    = (float)config->update_frames * config->frame_sec;
    int   relock_count  = (int)ceilf(RELOCK_SEC / update_sec);
    int   energy_frames = (int)roundf(ENERGY_WINDOW_SEC / config->frame_sec);
    if (relock_count > RELOCK_MAX_COUNT) return NULL;
    if (energy_frames < 1 || energy_frames > TRACKER_ENERGY_MAX_FRAMES) return NULL;

    // Allocate tracker
    tracker_t *tracker = calloc(1, sizeof(*tracker));
    if (tracker == NULL) return NULL;

    // Prepare the struct
    tracker->frame_sec     = config->frame_sec;
    tracker->update_sec    = update_sec;
    tracker->update_frames = config->update_frames;
    tracker->relock_count  = relock_count;

    // Enable FSM
    tracker_enable_fsm_config_t enable_fsm_config = {
        .on_level      = config->on_level,
        .off_frac      = FSM_OFF_FRAC,
        .level_tau_sec = FSM_LEVEL_TAU_SEC,
        .warmup_sec    = FSM_WARMUP_SEC,
        .cooldown_sec  = FSM_COOLDOWN_SEC,
        .update_sec    = tracker->update_sec,
    };
    tracker_enable_fsm_init(&tracker->enable_fsm, &enable_fsm_config);

    // Novelty energy tracker 
    tracker_energy_init(&tracker->energy, energy_frames);

    // NCO
    tracker_nco_init(&tracker->nco, config->frame_sec, config->tempo_min_bpm, config->tempo_max_bpm);

    // Phase Detector
    tracker_phase_detector_init(&tracker->phase_detector, config->frame_sec, PD_TAU_SEC);

    // Return constructed tracker
    return tracker;
}

void tracker_destroy(tracker_t *tracker)
{
    free(tracker);
}

void tracker_reset(tracker_t *tracker)
{
    tracker_unlock(tracker);
}

void tracker_tick(tracker_t *tracker, float novelty, tracker_output_t *out)
{
    // Add this frame to the last second of novelty, which shows how much is being played
    tracker_energy_process(&tracker->energy, novelty);

    // Once per tempogram update, decide whether anybody is playing. Done before the beat
    // clock moves, so that no beat goes out after the playing has stopped
    if (tracker->frames % (uint32_t)tracker->update_frames == 0) {
        float energy = tracker_energy_get(&tracker->energy);
        tracker_fsm_state_t state = tracker_enable_fsm_process(&tracker->enable_fsm, energy);
        if (state == TRACKER_SILENT) tracker_unlock(tracker);
    }

    // Apply one frame's share of the last phase correction. tracker_update spreads it over
    // many frames, because one big jump would make the MIDI clock uneven
    if (tracker->corr_left > 0) {
        tracker_nco_adjust_phase(&tracker->nco, tracker->corr_step);
        tracker->corr_left--;
    }

    // Move the beat clock forward one frame, and see if it reached a beat
    bool beat = tracker_nco_tick(&tracker->nco);

    // Note where in the beat this novelty landed. tracker_update reads the phase error from
    // this. Uses the phase after the clock moved, which is the phase at this frame
    if (tracker_nco_is_running(&tracker->nco)) {
        tracker_phase_detector_process(&tracker->phase_detector, novelty, tracker->nco.phase);
    }

    // Count the frame, to time the updates and tell how old a measurement is. Wraps after
    // 289 days, which is harmless
    tracker->frames++;

    // Report the beat at this frame, for the delay, tremolo and MIDI clock
    *out = (tracker_output_t){
        .state  = tracker->enable_fsm.state,
        .active = tracker_nco_is_running(&tracker->nco),
        .beat   = beat,
        .phase  = tracker->nco.phase,
        .bpm    = tracker->nco.bpm,
    };
}

bool tracker_update(tracker_t *tracker, const tracker_measurement_t *meas,
                    tracker_output_t *out)
{
    bool running = tracker_nco_is_running(&tracker->nco);
    bool locked = false;

    // No beat yet, but somebody is playing. Remember the tempo even before PLAYING, so
    // that the first lock can come as soon as the playing is trusted
    if (!running && tracker->enable_fsm.state != TRACKER_SILENT) {
        tracker_push_bpm(tracker->recent_bpm, &tracker->recent_count, LOCK_COUNT, meas->bpm);
    }

    switch (tracker->enable_fsm.state) {
    case TRACKER_SILENT:
        // Nothing to follow. tracker_tick has already stopped the beat clock
        break;

    case TRACKER_WARMUP:
    case TRACKER_COOLDOWN:
        // Not trusted enough to lock or correct. If there is a beat, it carries on as it
        // was, so that strings still ringing cannot steer it
        break;

    case TRACKER_PLAYING:
        if (!running) {
            // First lock, once the last few tempos agree
            float lock_bpm;
            if (tracker->recent_count == LOCK_COUNT &&
                tracker_tempos_agree(tracker->recent_bpm, LOCK_COUNT, LOCK_TOL, &lock_bpm)) {
                tracker_lock_to(tracker, meas, lock_bpm);
                locked = true;
            }
        } else {
            // Following a beat: see how far off it is, and whether to trust the measurement
            float error      = tracker_phase_detector_get_error(&tracker->phase_detector);
            float confidence = tracker_phase_detector_get_confidence(&tracker->phase_detector);
            float relock_bpm;
            tracker_gate_t gate =
                tracker_check_gates(tracker, meas->bpm, error, confidence, &relock_bpm);

            if (gate == GATE_ACCEPT) {
                tracker_apply_correction(tracker, error);
            } else if (gate == GATE_RELOCK) {
                tracker_lock_to(tracker, meas, relock_bpm);
                locked = true;
            }
            // GATE_IGNORE and GATE_REJECT: the beat carries on as it was
        }
        break;
    }

    // The beat clock may have changed since tracker_tick filled these in. Leave out->beat
    // alone, or a beat from this frame would be lost
    out->active = tracker_nco_is_running(&tracker->nco);
    out->phase  = tracker->nco.phase;
    out->bpm    = tracker->nco.bpm;
    return locked;
}
