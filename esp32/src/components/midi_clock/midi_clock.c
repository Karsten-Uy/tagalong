#include <math.h>
#include "midi_clock.h"
#include <stdlib.h>

// What is inside a midi_clock_t. Defined here and not in midi_clock.h, so that
// other components can only hold a pointer to one.
struct midi_clock {
    float frame_sec;
    bool  running;   // Start has been sent, and no Stop since
    int   next_tick; // the next tick to send, counted from the last beat. 0 is the beat
                     // itself, and MIDI_CLOCK_TICKS_PER_BEAT the next beat
};

// ---- Helpers ----------------------------------------------------------------

/**
  How long from now to send the tick that is due. The phase passed it a moment ago,
  inside this frame, so it goes out at the same point inside the next frame.

  @param clock  The clock; next_tick is the tick to send
  @param phase  The phase now, at or past the tick
  @param bpm    The tempo, above 0
  @return Seconds from now, 0 to frame_sec
 */
static float midi_clock_delay(const midi_clock_t *clock, float phase, float bpm)
{
    // How far the phase is past the tick, in beats
    float past = phase - (float)clock->next_tick / MIDI_CLOCK_TICKS_PER_BEAT;

    // The same in seconds
    float late = past / (bpm / 60.0f);

    return fmaxf(clock->frame_sec - late, 0.0f);
}

// ---- Public functions -------------------------------------------------------

midi_clock_t *midi_clock_create(const midi_clock_config_t *config)
{
    // Sanity check
    if (config->frame_sec <= 0) return NULL;

    // Allocate MIDI clock
    midi_clock_t *midi_clock = calloc(1, sizeof(*midi_clock));
    if (midi_clock == NULL) return NULL;

    midi_clock->frame_sec = config->frame_sec;
    midi_clock->running   = false;
    midi_clock->next_tick = 0;

    return midi_clock;
}

void midi_clock_destroy(midi_clock_t *clock)
{
    free(clock);
}

void midi_clock_relock(midi_clock_t *clock, float phase)
{
    if (!clock->running) return;

    // Jumped past the next tick: wait for the same tick in the next beat, or all the
    // ticks in between would go out at once
    if (phase * MIDI_CLOCK_TICKS_PER_BEAT > clock->next_tick) {
        clock->next_tick += MIDI_CLOCK_TICKS_PER_BEAT;
    }
}

void midi_clock_tick(midi_clock_t *clock, const midi_clock_beat_t *beat, midi_clock_output_t *out)
{
    // Clear out
    *out = (midi_clock_output_t){0};

    // No beat to follow: if the clock is running, stop it and set out->stop. 
    if (!beat->active) {
        out->stop      = clock->running;
        clock->running = false;
        return;
    }

    // There is a beat but the clock is stopped: start it, set out->start, and make the
    // next beat the first tick
    if (!clock->running) {
        clock->running   = true;
        out->start       = true;
        clock->next_tick = MIDI_CLOCK_TICKS_PER_BEAT;
    }

    // If a beat fell inside this frame, the phase went back by 1, so next_tick goes back
    // by one beat too.
    if (beat->beat) clock->next_tick -= MIDI_CLOCK_TICKS_PER_BEAT;

    // Send ticks that are due
    while (out->tick_count < MIDI_CLOCK_MAX_TICKS &&
        beat->phase * MIDI_CLOCK_TICKS_PER_BEAT >= clock->next_tick) {
        out->delay_sec[out->tick_count] = midi_clock_delay(clock, beat->phase, beat->bpm);
        out->tick_count++;
        clock->next_tick++;
    }
}
