/*

Runs the C tempogram on novelty from compare.py, with the settings the board uses.

Input:  <frames>, then for each frame: <novelty> <reset, 0 or 1>
Output: for each measurement: <newest frame> <centre age in frames> <centre phase> <bpm>

*/

#include "app_config.h"
#include "tempogram.h"
#include <stdio.h>

int main(void)
{
    const tempogram_config_t config = {
        .frame_sec     = (float)STFT_HOP_SAMPLES / AUDIO_SAMPLE_RATE_HZ,
        .update_frames = TEMPOGRAM_UPDATE_FRAMES,
        .tempo_min_bpm = TEMPO_MIN_BPM,
        .tempo_max_bpm = TEMPO_MAX_BPM,
    };
    tempogram_t *tempogram = tempogram_create(&config);
    if (tempogram == NULL) {
        fprintf(stderr, "tempogram_create refused the settings in app_config.h\n");
        return 1;
    }

    int frames;
    if (scanf("%d", &frames) != 1) return 2;

    for (int i = 0; i < frames; i++) {
        float novelty;
        int   reset;
        if (scanf("%f %d", &novelty, &reset) != 2) return 2;
        if (reset) tempogram_reset(tempogram);

        tempogram_measurement_t meas;
        if (tempogram_process(tempogram, novelty, &meas)) {
            printf("%u %.9g %.9g %.9g\n", (unsigned)meas.newest_frame,
                   (double)meas.centre_age_frames, (double)meas.centre_phase, (double)meas.bpm);
        }
    }
    return 0;
}
