#include "beat_clock.h"
#include <stdlib.h>

// What is inside a beat_clock_t. Defined here and not in beat_clock.h, so that
// other components can only hold a pointer to one.
struct beat_clock {
    float    frame_sec;
    float    phase;     // of the last output, whoever set it. Our own beat carries on from here
    bool     following; // what the last output said
    uint32_t tap_count; // of the last frame, to notice a new tap
};

// ---- Helpers ----------------------------------------------------------------

/**
  Use the tracker's beat for this frame.

  @param clock    The clock
  @param tracked  The tracker's beat, active
  @param out      Filled with the beat, except following
 */
static void beat_clock_follow(const beat_clock_t *clock, const beat_clock_tracked_t *tracked,
                              beat_clock_output_t *out)
{
    // Copy the bpm and the phase from tracked to out
    out->bpm   = tracked->bpm;
    out->phase = tracked->phase;

    // We just started following, so the beat comes from a new place: that is a jump
    if (!clock->following) {
        out->jumped = true;
    } else {
        out->beat = tracked->beat;
    }
}

/**
  Keep our own beat for this frame.

  @param clock     The clock
  @param settings  The newest settings
  @param out       Filled with the beat, except following
 */
static void beat_clock_run(const beat_clock_t *clock, const beat_clock_settings_t *settings,
                           beat_clock_output_t *out)
{
    // Without a held tempo there is nothing to follow either, so use the starting one
    if (settings->held) {
        out->bpm = settings->held_bpm;
    } else {
        out->bpm = settings->start_bpm;
    }

    // A new tap: the player says where the beat is, so go there instead of moving on
    if (clock->tap_count != settings->tap_count) {
        out->phase = settings->tap_phase;
        out->jumped = true;
        return;
    }

    // Carry on from the last phase by one frame. Past 1, a beat went by
    out->phase = clock->phase + out->bpm / 60.0f * clock->frame_sec;
    if (out->phase >= 1.0f) {
        out->phase -= 1.0f;
        out->beat = true;
    }
}

// ---- Public functions -------------------------------------------------------

beat_clock_t *beat_clock_create(const beat_clock_config_t *config)
{
    // Sanity check
    if (config->frame_sec <= 0) return NULL;

    // Allocate beat clock
    beat_clock_t *beat_clock = calloc(1, sizeof(*beat_clock));
    if (beat_clock == NULL) return NULL;

    // Prepare the struct
    beat_clock->frame_sec = config->frame_sec;

    return beat_clock;
}

void beat_clock_destroy(beat_clock_t *clock)
{
    free(clock);
}

void beat_clock_tick(beat_clock_t *clock, const beat_clock_tracked_t *tracked,
                     const beat_clock_settings_t *settings, beat_clock_output_t *out)
{
    *out = (beat_clock_output_t){0};

    // Follow the tracker if it has a beat, unless the player holds the tempo
    out->following = tracked->active && !settings->held;
    if (out->following) {
        beat_clock_follow(clock, tracked, out);
    } else {
        beat_clock_run(clock, settings, out);
    }

    // Remember this frame for the next one. Only now, because the helpers need the old values
    clock->phase     = out->phase;
    clock->following = out->following;
    clock->tap_count = settings->tap_count;
}

void beat_clock_correct(beat_clock_t *clock, const beat_clock_tracked_t *tracked, bool jumped,
                        beat_clock_output_t *out)
{
    // The correction is for the tracker's beat, and we are not using that one
    if (!out->following) return;

    out->bpm   = tracked->bpm;
    out->phase = tracked->phase;

    // No else: beat_clock_tick may have set these in this frame, and that must stay
    if (jumped) {
        out->jumped = true;
        out->beat   = false;
    }

    // The next frame carries on from the corrected phase
    clock->phase = out->phase;
}
