#include "fx_delay.h"
#include "dsp_math.h"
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
    float cross_threshold;   // samples; a change in delay time this large crossfades
    float cross_step;        // how much cross_gain rises per sample

    // Past audio, a ring buffer. Allocated on its own, because FX_NOTE_MAX_BEATS of
    // audio only fit in the external memory, and the rest of this struct should stay in the
    // fast one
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

    // Crossfade from delay_samples to next_delay_samples
    float cross_gain;         // 0 = not running, otherwise the share of the new time
    float next_delay_samples; // the time being faded to
};

// ---- Helpers ----------------------------------------------------------------

/**
  Work out target_delay_samples from the tempo and the note.

  @param delay  The delay, with bpm and note set
 */
static void fx_delay_update_target(fx_delay_t *delay)
{
    float samples = FX_NOTE_BEATS[delay->note] * 60.0f / delay->bpm * delay->sample_rate_hz;
    delay->target_delay_samples = dsp_clamp(samples, 1.0f, delay->max_delay_samples);
}

/**
  Step 1: move the current values one sample closer to their targets.

  @param delay  The delay
 */
static void fx_delay_smooth(fx_delay_t *delay)
{
    float diff = delay->target_delay_samples - delay->delay_samples;

    // No crossfade running: glide to a close time, start a crossfade to a far one
    if (delay->cross_gain == 0.0f) {
        if (fabsf(diff) < delay->cross_threshold) {
            // Glide
            delay->delay_samples += dsp_clamp(diff, -DELAY_MAX_STEP, DELAY_MAX_STEP);
        } else {
            // Crossfade
            delay->next_delay_samples = delay->target_delay_samples;
            delay->cross_gain = delay->cross_step;
        }    
    } else {
        // Continue a crossfade
        delay->cross_gain += delay->cross_step;

        // Finish a crossfade
        if (delay->cross_gain >= 1.0f) {
            delay->delay_samples = delay->next_delay_samples;
            delay->cross_gain    = 0.0f;
        }
    }
    
    // Move each value one small step towards its target    
    delay->mix           += delay->smooth * (delay->target_mix - delay->mix);
    delay->feedback      += delay->smooth * (delay->target_feedback - delay->feedback);
    delay->wet_gain      += delay->smooth * (delay->target_wet_gain - delay->wet_gain);
}

/**
  Step 2: read the sound from delay_samples ago. That is rarely a whole number, so
  it blends the two samples on either side.

  @param delay          The delay
  @param delay_samples  How far back to read, from 1 to max_delay_samples
  @return The delayed sample
 */
static float fx_delay_read(const fx_delay_t *delay, float delay_samples)
{
    // Isolate whole and fractional components
    int whole   = (int) delay_samples;
    float frac  = delay_samples - (float)whole;

    // Find the whole number indices of 2 samples around the fractional value, wrapping
    // accordingly
    int newer_idx = delay->buffer_index - whole;
    if (newer_idx < 0) newer_idx = delay->buffer_length + newer_idx;
    int older_idx = delay->buffer_index - whole - 1;
    if (older_idx < 0) older_idx = delay->buffer_length + older_idx;

    // Blend the two samples: the closer one counts more
    return delay->buffer[newer_idx] + frac * (delay->buffer[older_idx] - delay->buffer[newer_idx]);
}

/**
  Step 3: store a sample in the buffer, and move on to the next slot.

  @param delay   The delay
  @param sample  Sample to store
 */
static void fx_delay_write(fx_delay_t *delay, float sample)
{
    delay->buffer[delay->buffer_index] = sample;
    delay->buffer_index = (delay->buffer_index + 1) % delay->buffer_length;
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
    delay->cross_threshold   = DELAY_CROSSFADE_THRESHOLD_SEC * delay->sample_rate_hz;
    delay->cross_step        = 1.0f / (DELAY_CROSSFADE_TIME_SEC * delay->sample_rate_hz);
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

void fx_delay_destroy(fx_delay_t *delay)
{
    if (delay == NULL) return;
    free(delay->buffer);
    free(delay);
}

void fx_delay_reset(fx_delay_t *delay)
{
    // Clear the buffer and go back to its start. sizeof(delay->buffer) is only the
    // size of the pointer, so use buffer_length
    memset(delay->buffer, 0, delay->buffer_length * sizeof(float));
    delay->buffer_index = 0;

    // Set the four current values equal to their targets
    delay->delay_samples = delay->target_delay_samples;
    delay->mix           = delay->target_mix;
    delay->feedback      = delay->target_feedback;
    delay->wet_gain      = delay->target_wet_gain;

    // Stop any crossfade
    delay->cross_gain         = 0.0f;
    delay->next_delay_samples = delay->delay_samples;
}

void fx_delay_set_bpm(fx_delay_t *delay, float bpm)
{
    // ignore 0 and below, otherwise keep it and update the target
    if (bpm <= 0.0f) return;

    delay->bpm = bpm;
    fx_delay_update_target(delay);
}

void fx_delay_set_note(fx_delay_t *delay, fx_note_t note)
{
    if (note < 0 || note >= FX_NOTE_COUNT) return;

    delay->note = note;
    fx_delay_update_target(delay);
}

void fx_delay_set_mix(fx_delay_t *delay, float mix)
{
    delay->target_mix = dsp_clamp(mix, 0.0f, 1.0f);
}

void fx_delay_set_feedback(fx_delay_t *delay, float feedback)
{
    delay->target_feedback = dsp_clamp(feedback, 0.0f, DELAY_MAX_FEEDBACK);
}

void fx_delay_set_enabled(fx_delay_t *delay, bool enabled)
{
    delay->target_wet_gain = enabled ? 1.0f : 0.0f;
}

void fx_delay_process(fx_delay_t *delay, const float *in, float *out, int num_samples)
{
    for (int n = 0; n < num_samples; n++) {

        // extract in samples
        float dry = in[n];

        // Increment params towards their targets if applicable
        fx_delay_smooth(delay);

        // Get wet value
        float wet = fx_delay_read(delay, delay->delay_samples);

        if (delay->cross_gain > 0.0f) {
            wet += delay->cross_gain * (fx_delay_read(delay, delay->next_delay_samples) - wet);
        }

        // Write mixed value to ring buffer
        fx_delay_write(delay, dsp_clamp(dry + delay->feedback * wet, -1.0f, 1.0f));

        // Output the mix, limited to -1 to 1.
        float mix = delay->mix * delay->wet_gain;
        out[n] = dsp_clamp((1.0f - mix) * dry + mix * wet, -1.0f, 1.0f);
    }
}
