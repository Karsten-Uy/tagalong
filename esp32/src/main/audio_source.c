#include "audio_source.h"
#include <math.h>
#include "app_config.h"

#define CLICK_BPM       100.0f
#define CLICK_FREQ_HZ   1000.0f
#define CLICK_AMPLITUDE 0.2f    // quiet on purpose: full scale is 1.0
#define CLICK_TAU_SEC   0.01f   // how fast each click fades out
#define TWO_PI          6.28318531f

void audio_source_read(float *block, int num_samples)
{
    static int since_click = 0; // samples
    const int click_samples = (int)(60.0f / CLICK_BPM * AUDIO_SAMPLE_RATE_HZ);

    for (int i = 0; i < num_samples; i++) {
        float sec = (float)since_click / AUDIO_SAMPLE_RATE_HZ;
        block[i] = CLICK_AMPLITUDE * expf(-sec / CLICK_TAU_SEC) * sinf(TWO_PI * CLICK_FREQ_HZ * sec);
        if (++since_click == click_samples) since_click = 0;
    }
}
