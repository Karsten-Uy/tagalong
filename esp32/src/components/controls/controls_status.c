#include "controls_status.h"
#include "controls_priv.h"
#include "dsp_math.h"
#include <math.h>

int controls_peak_hold_update(controls_peak_hold_t *hold, uint32_t now_ms, float peak)
{
    // TODO 1: while the value being filled is HISTORY_STEP_MS old or more, go to the next one:
    // move index on (back to 0 after the last), set that value to 0, which drops the oldest,
    // and add HISTORY_STEP_MS to started_ms

    // TODO 2: raise the value at index to peak, if peak is louder

    // TODO 3: return the loudest of all the values, in percent, rounded (lroundf)
    (void)hold; (void)now_ms; (void)peak;
    return 0;
}

float controls_settled_update(controls_settled_t *settled, uint32_t now_ms, float tracked_bpm)
{
    // TODO 4: with no settled tempo yet, or when tracked_bpm is more than NEW_TEMPO away from
    // last_bpm (use controls_drift), start again: all zeros, with bpm = tracked_bpm.
    // Either way, set last_bpm for the next call

    // TODO 5: return bpm if the last value was stored less than HISTORY_STEP_MS ago. Not when
    // count is 0: then there is no last value

    // TODO 6: store tracked_bpm at index, and now_ms in stored_ms. Move index on (back to 0
    // after the last), and count up to CONTROLS_SETTLE_COUNT

    // TODO 7: once the history is full, find its highest and lowest tempo. Their order does not
    // matter, so go through the array from the start. If highest / lowest - 1 is at most
    // SETTLE_RANGE, the player has settled: bpm = tracked_bpm
    (void)settled; (void)now_ms;
    return tracked_bpm;
}

float controls_drift(float tracked_bpm, float reference_bpm)
{
    // TODO 8: work in octaves, where double time is exactly 1 and half time exactly -1:
    //   octaves = log2f(tracked / reference)
    // Take away the nearest whole number (roundf), which removes half and double. Then turn it
    // back into a ratio (exp2f), and subtract 1
    (void)tracked_bpm; (void)reference_bpm;
    return 0.0f;
}

int controls_drift_lights_update(controls_drift_lights_t *lights, bool valid, float drift)
{
    // TODO 9: turn off (side = 0) if it is not valid, the drift is smaller than DRIFT_OFF, or it
    // is now to the other side

    // TODO 10: if it is valid and at least DRIFT_ON, turn on the side it is to. In between the
    // two limits nothing changes, so the light does not flicker. Return side
    (void)valid; (void)drift;
    return lights->side;
}

float controls_beat_light(bool running, bool sure, float phase, float bpm)
{
    // TODO 11: return 0 if there is no real tempo

    // TODO 12: work out how long ago the beat was: the phase (dsp_wrap_phase, because it can dip
    // below 0) times the 60 / bpm seconds in a beat. The flash is 1 on the beat and fades from
    // there:  expf(-seconds / BEAT_FADE_SEC)

    // TODO 13: return the flash, times BEAT_DIM if it is not sure
    (void)running; (void)sure; (void)phase; (void)bpm;
    return 0.0f;
}
