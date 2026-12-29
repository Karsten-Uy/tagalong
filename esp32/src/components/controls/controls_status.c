#include "controls_status.h"
#include "controls_priv.h"
#include "dsp_math.h"
#include <math.h>

int controls_peak_hold_update(controls_peak_hold_t *hold, uint32_t now_ms, float peak)
{
    // Each value in the ring covers HISTORY_STEP_MS, which is many calls. Only when that time is
    // up, go to the next value and clear it: it still holds the oldest peak. All other calls skip
    // this loop, so the value at index keeps what the earlier calls put there.
    // It is a loop because a late call may have to go on by more than one value
    while (now_ms - hold->started_ms >= HISTORY_STEP_MS) {
        hold->index = (hold->index + 1) % CONTROLS_PEAK_COUNT;
        hold->peak[hold->index] = 0.0f;
        hold->started_ms += HISTORY_STEP_MS; // not now_ms: a late call must not make it longer
    }

    // Keep the loudest peak of all the calls that share this value, not the last one
    hold->peak[hold->index] = fmaxf(hold->peak[hold->index], peak);

    // The loudest of the whole ring. The peaks are 0 to 1, so stay in float until the end: an int
    // would cut nearly all of them down to 0
    float loudest_peak = 0.0f;
    for (int i = 0; i < CONTROLS_PEAK_COUNT; i++) {
        loudest_peak = fmaxf(loudest_peak, hold->peak[i]);
    }
    return (int)lroundf(100.0f * loudest_peak);
}

float controls_settled_update(controls_settled_t *settled, uint32_t now_ms, float tracked_bpm)
{
    // The first tempo, or a jump of more than NEW_TEMPO in either direction: a new song. Start
    // again from this tempo, with an empty history
    if (settled->bpm == 0 || fabsf(controls_drift(tracked_bpm, settled->last_bpm)) > NEW_TEMPO) {
        *settled = (controls_settled_t){.bpm = tracked_bpm}; // all other fields become 0
    }

    // On every call, so that the next one can notice a jump
    settled->last_bpm = tracked_bpm;

    // Store only one tempo per HISTORY_STEP_MS, and skip the calls in between. With an empty
    // history there is no last one to wait for, so store the first tempo at once
    if (settled->count > 0 && now_ms - settled->stored_ms < HISTORY_STEP_MS) {
        return settled->bpm;
    }

    // Store this tempo. Once the ring is full, it replaces the oldest one
    settled->recent[settled->index] = tracked_bpm;
    settled->stored_ms = now_ms;
    settled->index = (settled->index + 1) % CONTROLS_SETTLE_COUNT;
    if (settled->count < CONTROLS_SETTLE_COUNT) {
        settled->count++;
    }

    if (settled->count == CONTROLS_SETTLE_COUNT) {
        // The history is full. Find its highest and lowest tempo: each starts at the opposite
        // limit, so that any tempo replaces it
        float highest_tempo = BPM_MIN;
        float lowest_tempo = BPM_MAX;
        for (int i = 0; i < CONTROLS_SETTLE_COUNT; i++) {
            highest_tempo = fmaxf(highest_tempo, settled->recent[i]);
            lowest_tempo = fminf(lowest_tempo, settled->recent[i]);
        }

        // All of them within SETTLE_RANGE: the player holds this tempo, so it is the new reference
        if (highest_tempo / lowest_tempo - 1.0f <= SETTLE_RANGE) {
            settled->bpm = tracked_bpm;
        }
    }

    // The steady tempo, not tracked_bpm: the drift is measured against this
    return settled->bpm;
}

float controls_drift(float tracked_bpm, float reference_bpm)
{
    // How far apart the tempos are, in octaves: 0 = the same, 1 = double, -1 = half
    float octaves = log2f(tracked_bpm / reference_bpm);

    // The tracker may count the same beat at double or half the tempo, which is not drift. So
    // remove the whole octaves and keep what is left, then turn that back into a ratio.
    // Minus 1 makes it a fraction: a ratio of 1.02 is 0.02, or 2% fast
    return exp2f(octaves - roundf(octaves)) - 1.0f;
}

int controls_drift_lights_update(controls_drift_lights_t *lights, bool valid, float drift)
{
    // Turn off when it is unsure, when the drift is nearly gone, or when the wrong light is on:
    // side and drift have opposite signs, so their product is negative
    if (!valid || fabsf(drift) < DRIFT_OFF || drift * lights->side < 0) {
        lights->side = 0;
    }

    // Turn on the side that the drift is to. Between DRIFT_OFF and DRIFT_ON neither if changes
    // anything for that side, so a drift that hovers around one limit does not flicker
    if (valid && fabsf(drift) >= DRIFT_ON) {
        if (drift < 0.0f) {
            lights->side = -1;
        } else {
            lights->side = 1;
        }
    }
    return lights->side;
}

float controls_beat_light(bool running, bool sure, float phase, float bpm)
{
    // Without a real tempo there is no beat to show
    if (!running) {
        return 0;
    }

    // How long ago the beat was: the part of the beat that has passed, times the seconds in one
    // beat. A phase just below 0 wraps to just below 1: the next beat is still to come, so the
    // light stays dark until then
    float seconds = dsp_wrap_phase(phase) * 60.0f / bpm;

    // Full on the beat, then a fade: the jump up marks the beat, and the fade keeps the light on
    // long enough to see. It fades by time and not by phase, so a flash looks the same at every
    // tempo. After each BEAT_FADE_SEC, about a third (1/e) of the brightness is left
    float flash = expf(-seconds / BEAT_FADE_SEC);

    // Dimmer when the beat may be lost: it still flashes, but shows that it is a guess
    return sure ? flash : BEAT_DIM * flash;
}
