#include "tracker_enable_fsm_priv.h"
#include <assert.h>
#include <math.h>

// Whole updates that cover a time, at least 1
static int updates_for(float sec, float update_sec)
{
    int updates = (int)ceilf(sec / update_sec);
    return updates > 1 ? updates : 1;
}

// Jump up to louder playing, but fall slowly, so that one quiet bar does not
// drag the level down
static void follow_level(tracker_enable_fsm_t *fsm, float energy)
{
    if (energy > fsm->play_level) fsm->play_level = energy;
    else fsm->play_level = fsm->a_level * fsm->play_level + (1.0f - fsm->a_level) * energy;
}

void tracker_enable_fsm_init(tracker_enable_fsm_t *fsm, const tracker_enable_fsm_config_t *config)
{
    assert(config->update_sec > 0.0f && config->level_tau_sec > 0.0f);

    fsm->on_level = config->on_level;
    fsm->off_frac = config->off_frac;
    fsm->a_level = expf(-config->update_sec / config->level_tau_sec);
    fsm->warmup_updates = updates_for(config->warmup_sec, config->update_sec);
    fsm->cooldown_updates = updates_for(config->cooldown_sec, config->update_sec);

    fsm->state = TRACKER_SILENT;
    fsm->play_level = 0.0f;
    fsm->count = 0;
}

tracker_fsm_state_t tracker_enable_fsm_process(tracker_enable_fsm_t *fsm, float energy)
{
    float off_level = fsm->off_frac * fsm->play_level;

    switch (fsm->state) {
    case TRACKER_SILENT:
        if (energy > fsm->on_level) {
            fsm->state = TRACKER_WARMUP;
            fsm->count = 0;
            fsm->play_level = energy; // start learning how loud this section is
        }
        break;

    case TRACKER_WARMUP:
        if (energy < fsm->on_level) {
            fsm->state = TRACKER_SILENT;
        } else {
            follow_level(fsm, energy);
            fsm->count++;
            if (fsm->count >= fsm->warmup_updates) fsm->state = TRACKER_PLAYING;
        }
        break;

    case TRACKER_PLAYING:
        if (energy < off_level) {
            fsm->state = TRACKER_COOLDOWN; // the level is frozen from here
            fsm->count = 0;
        } else {
            follow_level(fsm, energy);
        }
        break;

    case TRACKER_COOLDOWN:
        if (energy > off_level) {
            fsm->state = TRACKER_PLAYING;
        } else {
            fsm->count++;
            if (fsm->count >= fsm->cooldown_updates) fsm->state = TRACKER_SILENT;
        }
        break;
    }
    return fsm->state;
}
