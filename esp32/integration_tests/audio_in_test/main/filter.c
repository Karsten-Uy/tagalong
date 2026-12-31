#include "filter.h"
#include <math.h>
#include <stdbool.h>

#define PI 3.14159265f

// Together these make a Butterworth filter: flat up to the cutoff
static const float stage_q[FILTER_STAGES] = {0.5412f, 1.3066f};

/**
  Set up every stage of a filter.

  @param filter          The filter
  @param cutoff_hz       Where it starts to cut
  @param sample_rate_hz  Samples per second
  @param highpass        Keep what is above cutoff_hz, not what is below it
 */
static void init_stages(filter_t *filter, float cutoff_hz, float sample_rate_hz, bool highpass)
{
    float angle = 2.0f * PI * cutoff_hz / sample_rate_hz;
    float cosine = cosf(angle);
    for (int i = 0; i < FILTER_STAGES; i++) {
        float alpha = sinf(angle) / (2.0f * stage_q[i]);
        float a0 = 1.0f + alpha;
        float edge = (highpass ? 1.0f + cosine : 1.0f - cosine) / (2.0f * a0);
        filter->stages[i] = (filter_stage_t){
            .b0 = edge,
            .b1 = highpass ? -2.0f * edge : 2.0f * edge,
            .b2 = edge,
            .a1 = -2.0f * cosine / a0,
            .a2 = (1.0f - alpha) / a0,
        };
    }
}

void filter_init_lowpass(filter_t *filter, float cutoff_hz, float sample_rate_hz)
{
    init_stages(filter, cutoff_hz, sample_rate_hz, false);
}

void filter_init_highpass(filter_t *filter, float cutoff_hz, float sample_rate_hz)
{
    init_stages(filter, cutoff_hz, sample_rate_hz, true);
}

float filter_process(filter_t *filter, float sample)
{
    for (int i = 0; i < FILTER_STAGES; i++) {
        filter_stage_t *s = &filter->stages[i];
        float out = s->b0 * sample + s->z1;
        s->z1 = s->b1 * sample - s->a1 * out + s->z2;
        s->z2 = s->b2 * sample - s->a2 * out;
        sample = out;
    }
    return sample;
}
