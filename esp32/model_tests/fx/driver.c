/*

Runs one C effect on audio from compare.py, with the settings the board uses.

Input:  <effect: delay or tremolo> <blocks>, then for each block:
          <changes>, then that many <setting> <value>, made before the block
          one block of samples
Output: every output sample, one per line

*/

#include "app_config.h"
#include "fx_delay.h"
#include "fx_tremolo.h"
#include <stdio.h>
#include <string.h>

static fx_delay_t *delay;     // only one of these two is used, the other is NULL
static fx_tremolo_t *tremolo;

// Returns false if the effect has no such setting
static bool change(const char *setting, float value)
{
    if (delay != NULL) {
        if (strcmp(setting, "bpm") == 0) fx_delay_set_bpm(delay, value);
        else if (strcmp(setting, "note") == 0) fx_delay_set_note(delay, (fx_note_t)value);
        else if (strcmp(setting, "mix") == 0) fx_delay_set_mix(delay, value);
        else if (strcmp(setting, "feedback") == 0) fx_delay_set_feedback(delay, value);
        else if (strcmp(setting, "enabled") == 0) fx_delay_set_enabled(delay, value != 0.0f);
        else if (strcmp(setting, "reset") == 0) fx_delay_reset(delay);
        else return false;
    } else {
        if (strcmp(setting, "bpm") == 0) fx_tremolo_set_bpm(tremolo, value);
        else if (strcmp(setting, "note") == 0) fx_tremolo_set_note(tremolo, (fx_note_t)value);
        else if (strcmp(setting, "depth") == 0) fx_tremolo_set_depth(tremolo, value);
        else if (strcmp(setting, "phase") == 0) fx_tremolo_set_phase(tremolo, value);
        else if (strcmp(setting, "enabled") == 0) fx_tremolo_set_enabled(tremolo, value != 0.0f);
        else if (strcmp(setting, "reset") == 0) fx_tremolo_reset(tremolo);
        else return false;
    }
    return true;
}

int main(void)
{
    char effect[16];
    int blocks;
    if (scanf("%15s %d", effect, &blocks) != 2) return 2;

    if (strcmp(effect, "delay") == 0) {
        const fx_delay_config_t config = {
            .sample_rate_hz = AUDIO_SAMPLE_RATE_HZ,
            .tempo_min_bpm  = TEMPO_MIN_BPM,
        };
        delay = fx_delay_create(&config);
    } else {
        const fx_tremolo_config_t config = {.sample_rate_hz = AUDIO_SAMPLE_RATE_HZ};
        tremolo = fx_tremolo_create(&config);
    }
    if (delay == NULL && tremolo == NULL) {
        fprintf(stderr, "%s refused the settings in app_config.h\n", effect);
        return 1;
    }

    for (int b = 0; b < blocks; b++) {
        int changes;
        if (scanf("%d", &changes) != 1) return 2;
        for (int k = 0; k < changes; k++) {
            char setting[16];
            float value;
            if (scanf("%15s %f", setting, &value) != 2) return 2;
            if (!change(setting, value)) {
                fprintf(stderr, "%s has no setting %s\n", effect, setting);
                return 1;
            }
        }

        // In place, as on the board
        float block[AUDIO_BLOCK_SAMPLES];
        for (int k = 0; k < AUDIO_BLOCK_SAMPLES; k++) {
            if (scanf("%f", &block[k]) != 1) return 2;
        }
        if (delay != NULL) fx_delay_process(delay, block, block, AUDIO_BLOCK_SAMPLES);
        else fx_tremolo_process(tremolo, block, block, AUDIO_BLOCK_SAMPLES);
        for (int k = 0; k < AUDIO_BLOCK_SAMPLES; k++) printf("%.9g\n", (double)block[k]);
    }
    return 0;
}
