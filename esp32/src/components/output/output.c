#include "output.h"
#include "dsp_math.h"
#include "output_priv.h"
#include <math.h>
#include <stdlib.h>

struct output {
    float fade_step; // how much of the way to a new setting to go per sample

    // Where each setting is going, and where it is now
    float gain_target;
    float gain;
    float mixed_target; // 0 = split, 1 = mixed
    float mixed;
};

// ---- Helpers ----------------------------------------------------------------

/**
  Soft limiter: leaves quiet samples as they are, and bends louder ones towards 1.

  @param sample  Any value
  @return The sample, between -1 and 1
 */
static float output_limit(float sample)
{
    float size = fabsf(sample);
    if (size <= LIMIT_KNEE)
        return sample;

    // tanhf starts out as a straight line and flattens towards 1, so there is no corner at the knee
    const float room = 1.0f - LIMIT_KNEE;
    float limited = LIMIT_KNEE + room * tanhf((size - LIMIT_KNEE) / room);
    return copysignf(limited, sample);
}

// ---- Public functions -------------------------------------------------------

output_t *output_create(const output_config_t *config)
{
    if (config->sample_rate_hz <= 0)
        return NULL;

    output_t *output = calloc(1, sizeof(*output));
    if (output == NULL)
        return NULL;

    output->fade_step = 1.0f - expf(-1.0f / (OUTPUT_FADE_SEC * (float)config->sample_rate_hz));
    output->gain_target = 1.0f;
    output->gain = 1.0f;
    return output;
}

void output_destroy(output_t *output) { free(output); }

void output_set_gain(output_t *output, float gain) { output->gain_target = fmaxf(gain, 0.0f); }

void output_set_mixed(output_t *output, bool mixed) { output->mixed_target = mixed ? 1.0f : 0.0f; }

void output_process(output_t *output, const float *guitar, const float *click, float *left,
                    float *right, int num_samples)
{
    for (int i = 0; i < num_samples; i++) {
        // Move the settings a little closer to where they are going
        output->gain += output->fade_step * (output->gain_target - output->gain);
        output->mixed += output->fade_step * (output->mixed_target - output->mixed);

        // Read both before writing, because left and right may be the same arrays
        float guitar_now = output->gain * guitar[i];
        float click_now = output->gain * click[i];

        // The right side is always only the click. The left side gets it too when mixed
        left[i] = output_limit(guitar_now + output->mixed * click_now);
        right[i] = output_limit(click_now);
    }
}
