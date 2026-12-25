/*

Runs the C novelty on audio from compare.py, with the settings the board uses.

Input:  <samples>, then that many samples
Output: every novelty value, one per line

*/

#include "app_config.h"
#include "novelty.h"
#include <stdio.h>

int main(void)
{
    const novelty_config_t config = {.hop_samples = STFT_HOP_SAMPLES};
    novelty_t *novelty = novelty_create(&config);
    if (novelty == NULL) {
        fprintf(stderr, "novelty_create refused the settings in app_config.h\n");
        return 1;
    }

    int samples;
    if (scanf("%d", &samples) != 1) return 2;

    // Whole blocks only, as on the board
    for (int i = 0; i + AUDIO_BLOCK_SAMPLES <= samples; i += AUDIO_BLOCK_SAMPLES) {
        float block[AUDIO_BLOCK_SAMPLES];
        for (int k = 0; k < AUDIO_BLOCK_SAMPLES; k++) {
            if (scanf("%f", &block[k]) != 1) return 2;
        }
        float value;
        if (novelty_process(novelty, block, AUDIO_BLOCK_SAMPLES, &value)) {
            printf("%.9g\n", (double)value);
        }
    }
    return 0;
}
