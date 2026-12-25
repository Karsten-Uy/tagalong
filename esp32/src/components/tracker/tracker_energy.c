#include "tracker_energy_priv.h"
#include <assert.h>

void tracker_energy_init(tracker_energy_t *energy, int win_frames)
{
    assert(win_frames >= 1 && win_frames <= TRACKER_ENERGY_MAX_FRAMES);

    energy->win_frames = win_frames;
    energy->index = 0;
    for (int k = 0; k < win_frames; k++) energy->squares[k] = 0.0f;
}

void tracker_energy_process(tracker_energy_t *energy, float novelty)
{
    energy->squares[energy->index] = novelty * novelty;
    energy->index++;
    if (energy->index == energy->win_frames) energy->index = 0;
}

float tracker_energy_get(const tracker_energy_t *energy)
{
    // Added up fresh each time. A running sum in float would slowly drift, and
    // the drift from loud playing could hide the silence after it.
    float sum = 0.0f;
    for (int k = 0; k < energy->win_frames; k++) sum += energy->squares[k];
    return sum;
}
