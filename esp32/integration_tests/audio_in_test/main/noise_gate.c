#include "noise_gate.h"
#include <math.h>
#include <stdbool.h>

#define TWO_PI          6.28318531f
#define LOWPASS_HZ      1000.0f // most of a guitar is below this, and most of the noise above it
#define ENVELOPE_SEC    0.05f  // how fast the measured level falls
#define CLOSE_FACTOR    0.7f   // close at this part of the opening level, so it does not flutter
#define FADE_IN_SEC     0.002f
#define FADE_OUT_SEC    0.15f

static float lowpass_step, envelope_keep, fade_in_step, fade_out_step;

static float lowpass_1, lowpass_2;
static float envelope;
static float open_level;
static float gain;
static bool  open;

void noise_gate_reset(float sample_rate_hz, float new_open_level)
{
    lowpass_step = 1.0f - expf(-TWO_PI * LOWPASS_HZ / sample_rate_hz);
    envelope_keep = expf(-1.0f / (ENVELOPE_SEC * sample_rate_hz));
    fade_in_step = 1.0f - expf(-1.0f / (FADE_IN_SEC * sample_rate_hz));
    fade_out_step = 1.0f - expf(-1.0f / (FADE_OUT_SEC * sample_rate_hz));

    open_level = new_open_level;
    lowpass_1 = 0.0f;
    lowpass_2 = 0.0f;
    envelope = 0.0f;
    gain = 1.0f;
    open = true;
}

void noise_gate_process(float *block, int num_samples)
{
    for (int i = 0; i < num_samples; i++) {
        // The level: rises at once, falls slowly
        lowpass_1 += lowpass_step * (block[i] - lowpass_1);
        lowpass_2 += lowpass_step * (lowpass_1 - lowpass_2);
        envelope = fmaxf(fabsf(lowpass_2), envelope * envelope_keep);

        if (envelope > open_level) open = true;
        if (envelope < CLOSE_FACTOR * open_level) open = false;

        // Fade, because switching at once would click
        gain += open ? fade_in_step * (1.0f - gain) : -fade_out_step * gain;
        block[i] *= gain;
    }
}

float noise_gate_level(void)
{
    return envelope;
}
