#include "tracker_nco_priv.h"
#include <assert.h>
#include <math.h>

void tracker_nco_init(tracker_nco_t *nco, float frame_sec, float tempo_min_bpm,
                      float tempo_max_bpm)
{
    assert(frame_sec > 0.0f);
    assert(tempo_min_bpm > 0.0f && tempo_min_bpm <= tempo_max_bpm);

    nco->frame_sec = frame_sec;
    nco->tempo_min_bpm = tempo_min_bpm;
    nco->tempo_max_bpm = tempo_max_bpm;
    tracker_nco_reset(nco);
}

bool tracker_nco_tick(tracker_nco_t *nco)
{
    if (!tracker_nco_is_running(nco)) return false;

    nco->phase += nco->bpm / 60.0f * nco->frame_sec;
    if (nco->phase < 1.0f) return false;

    // Keep the remainder: the beat fell inside this frame, not at its end
    nco->phase -= 1.0f;

    // A large forward correction can leave whole cycles over. Drop them, so
    // that one frame never gives two beats.
    if (nco->phase >= 1.0f) nco->phase -= floorf(nco->phase);
    return true;
}

void tracker_nco_lock(tracker_nco_t *nco, float phase, float bpm)
{
    assert(bpm > 0.0f);

    // floorf, not fmodf: fmodf keeps the sign, so -0.25 would stay negative
    nco->phase = phase - floorf(phase);
    if (nco->phase >= 1.0f) nco->phase = 0.0f; // a tiny negative phase rounds up to 1
    nco->bpm = bpm;
}

void tracker_nco_reset(tracker_nco_t *nco)
{
    nco->phase = 0.0f;
    nco->bpm = 0.0f;
}

void tracker_nco_adjust_phase(tracker_nco_t *nco, float delta_cycles)
{
    // Not wrapped on purpose: wrapping here would skip or repeat a beat
    nco->phase += delta_cycles;
}

void tracker_nco_adjust_bpm(tracker_nco_t *nco, float delta_bpm)
{
    if (!tracker_nco_is_running(nco)) return;
    nco->bpm = fminf(fmaxf(nco->bpm + delta_bpm, nco->tempo_min_bpm), nco->tempo_max_bpm);
}

bool tracker_nco_is_running(const tracker_nco_t *nco)
{
    return nco->bpm > 0.0f;
}
