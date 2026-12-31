#include "denoise.h"
#include "denoise_priv.h"
#include "dsp_math.h"
#include <math.h>
#include <stdbool.h>
#include <stdlib.h>

#define FILTER_STAGES 2

// The sharpness of each stage. Together they make a Butterworth filter: flat up to the cutoff, then
// 24 dB less per octave
static const float STAGE_Q[FILTER_STAGES] = {0.5412f, 1.3066f};

// One stage of the treble cut: a biquad low-pass filter
typedef struct {
    float b0, b1, b2, a1, a2;
    float z1, z2; // what it remembers of earlier samples
} filter_stage_t;

struct denoise {
    filter_stage_t stages[FILTER_STAGES];

    // How much each value moves per sample, worked out once
    float level_step;
    float envelope_keep;
    float fade_in_step;
    float fade_out_step;

    // The gate
    float lowpass_1; // two low-pass filters in a row
    float lowpass_2;
    float envelope; // how loud it is now
    float gain;     // 0 = silent, 1 = fully open
    bool open;      // where gain is going
};

// ---- Helpers ----------------------------------------------------------------

/**
  Set up one stage of the treble cut.

  @param stage           The stage
  @param q               Its sharpness
  @param sample_rate_hz  Samples per second
 */
static void denoise_init_stage(filter_stage_t *stage, float q, float sample_rate_hz)
{
    float angle = TWO_PI * TREBLE_CUT_HZ / sample_rate_hz;
    float cosine = cosf(angle);
    float alpha = sinf(angle) / (2.0f * q);
    float a0 = 1.0f + alpha;

    stage->b0 = (1.0f - cosine) / (2.0f * a0);
    stage->b1 = 2.0f * stage->b0;
    stage->b2 = stage->b0;
    stage->a1 = -2.0f * cosine / a0;
    stage->a2 = (1.0f - alpha) / a0;
}

/**
  Cut the treble of one sample.

  @param denoise  The denoise
  @param sample   The sample
  @return The sample without the treble
 */
static float denoise_cut_treble(denoise_t *denoise, float sample)
{
    for (int i = 0; i < FILTER_STAGES; i++) {
        filter_stage_t *s = &denoise->stages[i];
        float out = s->b0 * sample + s->z1;
        s->z1 = s->b1 * sample - s->a1 * out + s->z2;
        s->z2 = s->b2 * sample - s->a2 * out;
        sample = out;
    }
    return sample;
}

/**
  Move the gate on by one sample: measure how loud it is, decide, and fade.

  @param denoise  The denoise
  @param sample   The newest sample
  @return How much of the sound to let through, 0 to 1
 */
static float denoise_gate(denoise_t *denoise, float sample)
{
    // Measure without the treble, where most of the hiss is
    denoise->lowpass_1 += denoise->level_step * (sample - denoise->lowpass_1);
    denoise->lowpass_2 += denoise->level_step * (denoise->lowpass_1 - denoise->lowpass_2);

    // Rises at once, so that no pick attack is lost, and falls slowly
    float faded = denoise->envelope * denoise->envelope_keep;
    denoise->envelope = fmaxf(fabsf(denoise->lowpass_2), faded);

    if (denoise->envelope > GATE_OPEN_LEVEL)
        denoise->open = true;
    if (denoise->envelope < GATE_CLOSE_LEVEL)
        denoise->open = false;

    // Fade, because switching at once would click
    if (denoise->open) {
        denoise->gain += denoise->fade_in_step * (1.0f - denoise->gain);
    } else {
        denoise->gain -= denoise->fade_out_step * denoise->gain;
    }
    return denoise->gain;
}

// ---- Public functions -------------------------------------------------------

denoise_t *denoise_create(const denoise_config_t *config)
{
    // A filter only works below half of the sample rate
    if ((float)config->sample_rate_hz <= 2.0f * TREBLE_CUT_HZ)
        return NULL;

    denoise_t *denoise = calloc(1, sizeof(*denoise));
    if (denoise == NULL)
        return NULL;

    float rate = (float)config->sample_rate_hz;
    for (int i = 0; i < FILTER_STAGES; i++) {
        denoise_init_stage(&denoise->stages[i], STAGE_Q[i], rate);
    }
    denoise->level_step = 1.0f - expf(-TWO_PI * GATE_LOWPASS_HZ / rate);
    denoise->envelope_keep = expf(-1.0f / (GATE_ENVELOPE_SEC * rate));
    denoise->fade_in_step = 1.0f - expf(-1.0f / (GATE_FADE_IN_SEC * rate));
    denoise->fade_out_step = 1.0f - expf(-1.0f / (GATE_FADE_OUT_SEC * rate));
    return denoise;
}

void denoise_destroy(denoise_t *denoise) { free(denoise); }

void denoise_process(denoise_t *denoise, const float *in, float *out, int num_samples)
{
    for (int i = 0; i < num_samples; i++) {
        float sample = denoise_cut_treble(denoise, in[i]);
        out[i] = sample * denoise_gate(denoise, sample);
    }
}
