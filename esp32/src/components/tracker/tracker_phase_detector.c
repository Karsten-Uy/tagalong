#include "tracker_phase_detector_priv.h"
#include <assert.h>
#include <math.h>

#define TWO_PI    6.28318531f
#define MIN_LEVEL 1e-9f // quieter than this is silence: no confidence, no divide by 0

void tracker_phase_detector_init(tracker_phase_detector_t *pd, float frame_sec, float tau_sec)
{
    assert(frame_sec > 0.0f && tau_sec > 0.0f);

    pd->a = 1.0f - expf(-frame_sec / tau_sec);
    pd->settle_frames = (int)ceilf(tau_sec / frame_sec);
    tracker_phase_detector_reset(pd);
}

void tracker_phase_detector_reset(tracker_phase_detector_t *pd)
{
    pd->i = 0.0f;
    pd->q = 0.0f;
    pd->level = 0.0f;
    pd->frames = 0;
}

void tracker_phase_detector_process(tracker_phase_detector_t *pd, float novelty, float nco_phase)
{
    // Novelty at phase p adds a vector at angle 2*pi*p. Novelty that keeps
    // landing at one phase adds up; novelty spread over the beat cancels out.
    float angle = TWO_PI * nco_phase;
    pd->i += pd->a * (novelty * cosf(angle) - pd->i);
    pd->q += pd->a * (novelty * sinf(angle) - pd->q);
    pd->level += pd->a * (novelty - pd->level);

    // Stop at settle_frames: nothing needs more, and it can never overflow
    if (pd->frames < pd->settle_frames) pd->frames++;
}

float tracker_phase_detector_get_error(const tracker_phase_detector_t *pd)
{
    // An NCO that is behind by e has only reached phase -e when the beat
    // lands, hence the minus sign
    return -atan2f(pd->q, pd->i) / TWO_PI;
}

float tracker_phase_detector_get_confidence(const tracker_phase_detector_t *pd)
{
    if (pd->frames < pd->settle_frames || pd->level <= MIN_LEVEL) return 0.0f;
    return sqrtf(pd->i * pd->i + pd->q * pd->q) / pd->level;
}
