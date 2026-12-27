#pragma once
#include <math.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
  Maths that more than one component needs. Header-only. Only add something here
  once a second component needs it; tuned numbers stay in each component.
*/

#define TWO_PI 6.28318531f

/**
  @return value, limited to the range low to high
 */
static inline float dsp_clamp(float value, float low, float high)
{
    return fminf(fmaxf(value, low), high);
}

/**
  Fill in a Hann window: 0 at the start, 1 in the middle. Slow, so call it during
  setup. Divides by length, not length - 1, to match the model.

  @param window  Filled with length values
  @param length  Window length, at least 1
 */
static inline void dsp_hann(float *window, int length)
{
    for (int i = 0; i < length; i++) {
        window[i] = 0.5f - 0.5f * cosf(TWO_PI * (float)i / (float)length);
    }
}

/**
  @param phase  Any phase in cycles, also negative
  @return The phase wrapped to 0 to 1 cycles; never exactly 1
 */
static inline float dsp_wrap_phase(float phase)
{
    // floorf, not fmodf: fmodf keeps the sign, so -0.25 would stay negative
    phase -= floorf(phase);
    return phase < 1.0f ? phase : 0.0f; // a tiny negative phase rounds up to 1
}

#ifdef __cplusplus
}
#endif
