#include "controls_tempo.h"
#include "controls_priv.h"
#include "dsp_math.h"
#include <math.h>

static const float tap_ratios[] = TAP_RATIOS;

// ---- Helpers ----------------------------------------------------------------

/**
  Add a tap to the end of the history. Once it is full, the oldest one drops out.

  @param tempo   The tempo
  @param now_ms  When the tap came
 */
static void controls_tempo_push_tap(controls_tempo_t *tempo, uint32_t now_ms)
{
    if (tempo->tap_count < CONTROLS_TAP_MAX) {
        tempo->tap_ms[tempo->tap_count] = now_ms;
        tempo->tap_count++;
    } else {

        // Full: move everything down one place, which drops the oldest
        for (int i = 1; i < CONTROLS_TAP_MAX; i++) {
            tempo->tap_ms[i - 1] = tempo->tap_ms[i];
        }
        tempo->tap_ms[CONTROLS_TAP_MAX - 1] = now_ms;
    }
}

/**
  Correct a tapped tempo with the tracked one. The tracker often finds the right beat but
  counts it at half or double, and its number is more exact than a foot.

  @param bpm          The tapped tempo
  @param tracked_bpm  The tracker's tempo, or 0
  @return tracked_bpm times one of TAP_RATIOS if bpm is close to that, else bpm
 */
static float controls_tempo_snap(float bpm, float tracked_bpm)
{
    // Nothing to correct it with
    if (tracked_bpm == 0.0f)
        return bpm;

    // A tap close to half or double the tracked tempo is the same beat, counted right.
    // Use the tracker's number for it
    for (size_t i = 0; i < sizeof(tap_ratios) / sizeof(tap_ratios[0]); i++) {
        float target = tracked_bpm * tap_ratios[i];
        if (fabsf(bpm / target - 1.0f) < TAP_RATIO_TOL)
            return target;
    }

    // close to neither: the player means a tempo of their own
    return bpm;
}

// ---- Public functions -------------------------------------------------------

void controls_tempo_init(controls_tempo_t *tempo)
{
    *tempo = (controls_tempo_t){.start_bpm = BPM_START};
}

bool controls_tempo_tap(controls_tempo_t *tempo, uint32_t now_ms, float tracked_bpm)
{
    // Does this tap belong with the one before it? That depends on the gap between them.
    // The first tap ever has nothing to compare with
    if (tempo->tap_count > 0) {
        uint32_t gap = now_ms - tempo->tap_ms[tempo->tap_count - 1];
        if (gap < TAP_MIN_MS)
            return false; // the switch bouncing: not a real tap, so change nothing
        if (gap > TAP_TIMEOUT_MS)
            tempo->tap_count = 0; // too long ago: this tap is the first of a new count
    }

    // Every tap may still become a long press, so start timing it. Then remember when it came
    controls_hold_press(&tempo->hold, now_ms);
    controls_tempo_push_tap(tempo, now_ms);

    // One tap has no gap to measure yet, so it cannot set a tempo
    if (tempo->tap_count == 1) {
        return false;
    }

    // The average tempo over all the taps. There is one beat between each two taps, so one
    // fewer than there are taps. 60000 ms in a minute
    int beats = tempo->tap_count - 1;
    float bpm = 60000.0f * beats / (now_ms - tempo->tap_ms[0]);

    // The tracker may have the same beat at half or double, with a more exact number
    bpm = controls_tempo_snap(bpm, tracked_bpm);

    // Keep this tempo now, and prefer tempos near it once the pedal follows again
    tempo->held = true;
    tempo->held_bpm = bpm;
    tempo->hint_bpm = bpm;
    return true;
}

void controls_tempo_release(controls_tempo_t *tempo)
{
    // Only the press is over: the tempo stays held. A short press was a tap, and that already
    // happened when the switch went down
    controls_hold_release(&tempo->hold);
}

void controls_tempo_check_hold(controls_tempo_t *tempo, uint32_t now_ms, float tracked_bpm)
{
    // Only a long press does something here. This is true once per press, after
    // HOLD_PRESS_MS
    if (!controls_hold_check(&tempo->hold, now_ms)) {
        return;
    }

    // Hold if it was following, follow if it was holding
    tempo->held = !tempo->held;

    // Now held: keep the tempo of the playing, or the starting one when there is no beat. Not
    // the hint, because the player did not choose this tempo
    if (tempo->held) {
        if (tracked_bpm == 0.0f) {
            tempo->held_bpm = tempo->start_bpm;
        } else {
            tempo->held_bpm = tracked_bpm;
        }
    }

    // This press was not a tap, so the next tap starts a new count
    tempo->tap_count = 0;
}

void controls_tempo_nudge(controls_tempo_t *tempo, int step, float tracked_bpm)
{
    // Start from the tempo that the effects use now
    float in_use_bpm = tempo->start_bpm;
    if (tempo->held)
        in_use_bpm = tempo->held_bpm;
    else if (tracked_bpm > 0.0f)
        in_use_bpm = tracked_bpm;

    // Go to the next whole number: 99.86 and + gives 101
    float clamped_bpm = dsp_clamp(roundf(in_use_bpm + step), BPM_MIN, BPM_MAX);

    // The player chose this tempo, so prefer tempos near it. The next tap starts a new count
    tempo->hint_bpm = clamped_bpm;
    tempo->tap_count = 0;

    // With a beat, hold the new tempo, or the tracker would replace it at once. Without one,
    // only move the starting tempo, so that the pedal still follows once somebody plays
    if (tempo->held || tracked_bpm > 0.0f) {
        tempo->held = true;
        tempo->held_bpm = clamped_bpm;
    } else {
        tempo->start_bpm = clamped_bpm;
    }
}

void controls_tempo_listen_again(controls_tempo_t *tempo)
{
    tempo->held = false;
    tempo->tap_count = 0;
    controls_hold_release(&tempo->hold);

    if (tempo->hint_bpm > 0.0f) {
        tempo->start_bpm = tempo->hint_bpm;
    }
}

void controls_tempo_update(controls_tempo_t *tempo, float tracked_bpm)
{
    // Remember the tempo in use, to carry on from if the beat is lost. With neither of these
    // the beat is lost now, so keep the last one
    if (tempo->held) {
        tempo->start_bpm = tempo->held_bpm;
    } else if (tracked_bpm > 0.0f) {
        tempo->start_bpm = tracked_bpm;
    }
}
