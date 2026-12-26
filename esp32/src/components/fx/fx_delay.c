#include "fx_delay.h"
#include "fx_priv.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

// What is inside an fx_delay_t. Defined here and not in fx_delay.h, so that other
// components can only hold a pointer to one.
struct fx_delay {
    // Fixed after fx_delay_create
    float sample_rate_hz;
    float max_delay_samples; // longest note at the slowest tempo
    float smooth;            // share of the way to the target that each sample moves

    // Past audio, a ring buffer. Allocated on its own, because at 4 s it only fits
    // in the external memory, and the rest of this struct should stay in the fast one
    float *buffer;
    int    buffer_length;
    int    buffer_index;     // where the next sample goes

    // Targets: only the set functions change these
    float     bpm;
    fx_note_t note;
    float     target_delay_samples;
    float     target_mix;
    float     target_feedback;
    float     target_wet_gain; // 1 = on, 0 = off

    // Current values: move towards the targets, one sample at a time
    float delay_samples;
    float mix;
    float feedback;
    float wet_gain;
};

// ---- Helpers ----------------------------------------------------------------

/**
  @return value, limited to the range low to high
 */
static float clamp(float value, float low, float high)
{
    return fminf(fmaxf(value, low), high);
}

/**
  Work out target_delay_samples from the tempo and the note.

  @param delay  The delay, with bpm and note set
 */
static void fx_delay_update_target(fx_delay_t *delay)
{
    // TODO: samples in one beat (60 / bpm seconds), times the note's length in beats
    // (FX_NOTE_BEATS). Limit it to 1 to max_delay_samples
    (void)delay;
}

/**
  Step 1: move the current values one sample closer to their targets.

  @param delay  The delay
 */
static void fx_delay_smooth(fx_delay_t *delay)
{
    // TODO: delay_samples moves by the difference to its target, but by at most
    // DELAY_MAX_STEP either way

    // TODO: mix, feedback and wet_gain each move by smooth * (target - current)
    (void)delay;
}

/**
  Step 2: read the sound from delay_samples ago. That is rarely a whole number, so
  it blends the two samples on either side.

  @param delay  The delay
  @return The delayed sample
 */
static float fx_delay_read(const fx_delay_t *delay)
{
    // TODO: split delay_samples into a whole part and a fraction (26460.25 -> 26460, 0.25)

    // TODO: find the two samples: "newer" is the whole part behind buffer_index, "older" is
    // one further back. An index below 0 wraps round: add buffer_length. (Python's % does
    // this by itself, but in C -3 % 10 is -3)

    // TODO: return newer + fraction * (older - newer)
    (void)delay;
    return 0.0f;
}

/**
  Step 3: store a sample in the buffer, and move on to the next slot.

  @param delay   The delay
  @param sample  Sample to store
 */
static void fx_delay_write(fx_delay_t *delay, float sample)
{
    // TODO: store it at buffer_index, then advance buffer_index, back to 0 at the end
    (void)delay;
    (void)sample;
}

// ---- Public functions -------------------------------------------------------

fx_delay_t *fx_delay_create(const fx_delay_config_t *config)
{
    if (config->sample_rate_hz <= 0 || config->tempo_min_bpm <= 0.0f) return NULL;

    // Allocate Delay
    fx_delay_t *delay = calloc(1, sizeof(*delay));
    if (delay == NULL) return NULL;

    // Prepare the struct
    delay->sample_rate_hz    = (float)config->sample_rate_hz;
    delay->max_delay_samples = FX_NOTE_MAX_BEATS * 60.0f / config->tempo_min_bpm * delay->sample_rate_hz;
    delay->smooth            = -expm1f(-1.0f / (DELAY_SMOOTH_SEC * delay->sample_rate_hz)); // 1 - exp(...)
    delay->buffer_length     = (int)delay->max_delay_samples + 2; // room for "older", and for rounding

    // Allocate the buffer
    delay->buffer = calloc((size_t)delay->buffer_length, sizeof(float));
    if (delay->buffer == NULL) {
        free(delay);
        return NULL;
    }

    // Set the targets. Needs max_delay_samples, which limits the delay time
    fx_delay_set_bpm(delay, DELAY_DEFAULT_BPM);
    fx_delay_set_note(delay, DELAY_DEFAULT_NOTE);
    fx_delay_set_mix(delay, DELAY_DEFAULT_MIX);
    fx_delay_set_feedback(delay, DELAY_DEFAULT_FEEDBACK);
    fx_delay_set_enabled(delay, true);

    // Start on those targets, with no fade or glide
    fx_delay_reset(delay);

    return delay;
}

void fx_delay_reset(fx_delay_t *delay)
{
    // TODO: clear the buffer and go back to its start. sizeof(delay->buffer) is only the
    // size of the pointer, so use buffer_length

    // TODO: set the four current values equal to their targets
    (void)delay;
}

void fx_delay_set_bpm(fx_delay_t *delay, float bpm)
{
    // TODO: ignore 0 and below, otherwise keep it and update the target
    (void)bpm;
    fx_delay_update_target(delay);
}

void fx_delay_set_note(fx_delay_t *delay, fx_note_t note)
{
    // TODO: ignore a note outside 0 to FX_NOTE_COUNT - 1, because it would read past the
    // end of FX_NOTE_BEATS. Otherwise keep it and update the target
    (void)note;
    fx_delay_update_target(delay);
}

void fx_delay_set_mix(fx_delay_t *delay, float mix)
{
    // TODO: limit to 0 to 1, and set the target
    (void)delay;
    (void)mix;
}

void fx_delay_set_feedback(fx_delay_t *delay, float feedback)
{
    // TODO: limit to 0 to DELAY_MAX_FEEDBACK, and set the target
    (void)delay;
    (void)feedback;
}

void fx_delay_set_enabled(fx_delay_t *delay, bool enabled)
{
    // TODO: set target_wet_gain to 1 or 0
    (void)delay;
    (void)enabled;
}

void fx_delay_process(fx_delay_t *delay, const float *in, float *out, int num_samples)
{
    for (int n = 0; n < num_samples; n++) {
        float dry = in[n]; // copied first, because out can be the same array

        fx_delay_smooth(delay);
        float wet = fx_delay_read(delay);

        // TODO: store dry + feedback * wet, limited to -1 to 1, instead of only dry
        fx_delay_write(delay, dry);

        // TODO: output the mix, limited to -1 to 1. The share of wet is mix * wet_gain, and
        // dry gets the rest. Until then this passes the input through
        (void)wet;
        out[n] = clamp(dry, -1.0f, 1.0f);
    }
}
