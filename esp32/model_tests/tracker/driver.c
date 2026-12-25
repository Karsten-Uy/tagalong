/*

Runs the C tracker on a song from compare.py, with the settings the board uses.

Input:  <frames> <centre_age_frames>
        then per frame: <novelty> <1 if there is a measurement> <bpm> <centre_phase>
Output: per frame: <state> <active> <beat> <phase> <bpm> <locked>

*/

#include "app_config.h"
#include "tracker.h"
#include <stdio.h>

int main(void)
{
    const tracker_config_t config = {
        .frame_sec = (float)STFT_HOP_SAMPLES / AUDIO_SAMPLE_RATE_HZ,
        .update_frames = TEMPOGRAM_UPDATE_FRAMES,
        .tempo_min_bpm = TEMPO_MIN_BPM,
        .tempo_max_bpm = TEMPO_MAX_BPM,
        .on_level = TRACKER_ON_LEVEL,
    };
    tracker_t *tracker = tracker_create(&config);
    if (tracker == NULL) {
        fprintf(stderr, "tracker_create refused the settings in app_config.h\n");
        return 1;
    }

    int frames;
    float centre_age;
    if (scanf("%d %f", &frames, &centre_age) != 2) return 2;

    for (int k = 0; k < frames; k++) {
        float novelty, bpm, phase;
        int measured;
        if (scanf("%f %d %f %f", &novelty, &measured, &bpm, &phase) != 4) return 2;

        tracker_output_t out;
        bool locked = false;
        tracker_tick(tracker, novelty, &out);
        if (measured) {
            tracker_measurement_t meas = {
                .newest_frame = (uint32_t)k,
                .centre_age_frames = centre_age,
                .centre_phase = phase,
                .bpm = bpm,
            };
            locked = tracker_update(tracker, &meas, &out);
        }
        printf("%d %d %d %.8f %.6f %d\n", out.state, out.active, out.beat, (double)out.phase,
               (double)out.bpm, locked);
    }
    return 0;
}
