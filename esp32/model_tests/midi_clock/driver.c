/*

Runs the C MIDI clock on the beats from compare.py, with the settings the board uses.

Input:  <frames>
        then per frame: <1 if the phase jumps after it> <active> <beat> <phase> <bpm>
        and after a frame with a jump: <new phase>
Output: per frame: <start> <stop> <tick_count> <delay_sec of each of MIDI_CLOCK_MAX_TICKS>

*/

#include "app_config.h"
#include "midi_clock.h"
#include <stdio.h>

int main(void)
{
    const midi_clock_config_t config = {
        .frame_sec = (float)STFT_HOP_SAMPLES / AUDIO_SAMPLE_RATE_HZ,
    };
    midi_clock_t *clock = midi_clock_create(&config);
    if (clock == NULL) {
        fprintf(stderr, "midi_clock_create refused the settings in app_config.h\n");
        return 1;
    }

    int frames;
    if (scanf("%d", &frames) != 1) return 2;

    for (int k = 0; k < frames; k++) {
        int jumped, active, beat;
        float phase, bpm;
        if (scanf("%d %d %d %f %f", &jumped, &active, &beat, &phase, &bpm) != 5) return 2;

        midi_clock_output_t out;
        midi_clock_tick(clock, &(midi_clock_beat_t){active, beat, phase, bpm}, &out);
        printf("%d %d %d", out.start, out.stop, out.tick_count);
        for (int i = 0; i < MIDI_CLOCK_MAX_TICKS; i++) {
            printf(" %.9g", i < out.tick_count ? (double)out.delay_sec[i] : 0.0);
        }
        printf("\n");

        // tracker_update comes after the tick of the same frame, and moves the phase
        if (jumped) {
            if (scanf("%f", &phase) != 1) return 2;
            midi_clock_relock(clock, phase);
        }
    }
    return 0;
}
