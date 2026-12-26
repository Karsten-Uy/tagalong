/*

Times the effects, novelty, tempogram, tracker and MIDI clock on the board. See README.md
for the limits.

*/

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include "app_config.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "fx_delay.h"
#include "fx_tremolo.h"
#include "midi_clock.h"
#include "novelty.h"
#include "tempogram.h"
#include "tracker.h"

#define TEST_FRAMES     2584    // 15 s: the 8 s window fills, the tracker locks, then follows
#define TEST_BPM        100.0f
#define BURST_AMPLITUDE 0.5f
#define BURST_TAU_SEC   0.03f   // how fast each burst fades out
#define LIMIT_FRAC      0.5f    // of the time available; the rest is for the other tasks
#define NOTE_FRAMES     200     // the delay gets another note this often, so it crossfades

#define FRAME_SEC ((float)STFT_HOP_SAMPLES / AUDIO_SAMPLE_RATE_HZ)
#define BLOCK_SEC ((float)AUDIO_BLOCK_SAMPLES / AUDIO_SAMPLE_RATE_HZ)

static const char *TAG = "timing_test";

static float block[AUDIO_BLOCK_SAMPLES];

// The next block of a noise burst on every beat, so that the tracker has a beat to follow
static void fill_block(void)
{
    static int since_beat = 0; // samples
    const int beat_samples = (int)(60.0f / TEST_BPM * AUDIO_SAMPLE_RATE_HZ);

    for (int i = 0; i < AUDIO_BLOCK_SAMPLES; i++) {
        float noise = 2.0f * (float)rand() / (float)RAND_MAX - 1.0f;
        float fade  = expf(-(float)since_beat / (BURST_TAU_SEC * AUDIO_SAMPLE_RATE_HZ));
        block[i] = BURST_AMPLITUDE * fade * noise;
        if (++since_beat == beat_samples) since_beat = 0;
    }
}

static int64_t longest(int64_t a, int64_t b)
{
    return a > b ? a : b;
}

// Logs the result. Returns true if it is within the limit
static bool check(const char *name, int64_t took_us, float available_sec)
{
    float available_us = available_sec * 1e6f;
    bool  ok           = (float)took_us <= LIMIT_FRAC * available_us;
    ESP_LOGI(TAG, "%s: %lld us of %.0f (%.1f%%)  %s", name, (long long)took_us,
             (double)available_us, (double)(100.0f * (float)took_us / available_us),
             ok ? "PASS" : "FAIL");
    return ok;
}

void app_main(void)
{
    const novelty_config_t novelty_cfg = {.hop_samples = STFT_HOP_SAMPLES};
    const tempogram_config_t tempogram_cfg = {
        .frame_sec     = FRAME_SEC,
        .update_frames = TEMPOGRAM_UPDATE_FRAMES,
        .tempo_min_bpm = TEMPO_MIN_BPM,
        .tempo_max_bpm = TEMPO_MAX_BPM,
    };
    const tracker_config_t tracker_cfg = {
        .frame_sec     = FRAME_SEC,
        .update_frames = TEMPOGRAM_UPDATE_FRAMES,
        .tempo_min_bpm = TEMPO_MIN_BPM,
        .tempo_max_bpm = TEMPO_MAX_BPM,
        .on_level      = TRACKER_ON_LEVEL,
    };
    novelty_t   *novelty   = novelty_create(&novelty_cfg);
    tempogram_t *tempogram = tempogram_create(&tempogram_cfg);
    tracker_t   *tracker   = tracker_create(&tracker_cfg);
    if (novelty == NULL || tempogram == NULL || tracker == NULL) {
        ESP_LOGE(TAG, "FAIL: could not create the novelty, tempogram or tracker");
        return;
    }

    const fx_delay_config_t delay_cfg = {
        .sample_rate_hz = AUDIO_SAMPLE_RATE_HZ,
        .tempo_min_bpm  = TEMPO_MIN_BPM,
    };
    const fx_tremolo_config_t tremolo_cfg = {.sample_rate_hz = AUDIO_SAMPLE_RATE_HZ};
    const midi_clock_config_t midi_cfg    = {.frame_sec = FRAME_SEC};
    fx_delay_t   *delay   = fx_delay_create(&delay_cfg);
    fx_tremolo_t *tremolo = fx_tremolo_create(&tremolo_cfg);
    midi_clock_t *midi    = midi_clock_create(&midi_cfg);
    if (delay == NULL || tremolo == NULL || midi == NULL) {
        ESP_LOGE(TAG, "FAIL: could not create the delay, tremolo or MIDI clock");
        return;
    }

    ESP_LOGI(TAG, "timing %d frames, this takes a few seconds", TEST_FRAMES);

    // The longest times, in microseconds
    int64_t novelty_us   = 0;
    int64_t tracker_us   = 0;
    int64_t midi_us      = 0;
    int64_t frame_us     = 0; // novelty, tracker and MIDI clock together, in the same frame
    int64_t tempogram_us = 0;
    int64_t delay_us     = 0;
    int64_t tremolo_us   = 0;
    int64_t block_us     = 0; // both effects together, in the same block

    int64_t this_novelty_us = 0; // all the blocks of the current frame
    int     following       = 0; // measurements that came while there was a beat to follow
    int     ticks           = 0; // MIDI clock ticks
    tracker_output_t out    = {0};

    for (int frame = 0; frame < TEST_FRAMES;) {
        fill_block();

        float   value;
        int64_t start = esp_timer_get_time();
        bool    ready = novelty_process(novelty, block, AUDIO_BLOCK_SAMPLES, &value);
        this_novelty_us += esp_timer_get_time() - start;

        // The effects, with the newest tempo, like in the audio task. After the novelty,
        // because they change the block
        start = esp_timer_get_time();
        if (out.active) fx_delay_set_bpm(delay, out.bpm);
        fx_delay_process(delay, block, block, AUDIO_BLOCK_SAMPLES);
        int64_t this_delay_us = esp_timer_get_time() - start;

        start = esp_timer_get_time();
        if (out.active) {
            fx_tremolo_set_bpm(tremolo, out.bpm);
            fx_tremolo_set_phase(tremolo, out.phase);
        }
        fx_tremolo_process(tremolo, block, block, AUDIO_BLOCK_SAMPLES);
        int64_t this_tremolo_us = esp_timer_get_time() - start;

        delay_us   = longest(delay_us, this_delay_us);
        tremolo_us = longest(tremolo_us, this_tremolo_us);
        block_us   = longest(block_us, this_delay_us + this_tremolo_us);
        if (!ready) continue;

        start = esp_timer_get_time();
        tracker_tick(tracker, value, &out);
        int64_t this_tracker_us = esp_timer_get_time() - start;

        const midi_clock_beat_t beat = {
            .active = out.active,
            .beat   = out.beat,
            .phase  = out.phase,
            .bpm    = out.bpm,
        };
        midi_clock_output_t midi_out;
        start = esp_timer_get_time();
        midi_clock_tick(midi, &beat, &midi_out);
        int64_t this_midi_us = esp_timer_get_time() - start;
        ticks += midi_out.tick_count;

        tempogram_measurement_t meas;
        start = esp_timer_get_time();
        bool measured = tempogram_process(tempogram, value, &meas);
        tempogram_us = longest(tempogram_us, esp_timer_get_time() - start);

        if (measured) {
            if (out.active) following++;
            const tracker_measurement_t tracker_meas = {
                .newest_frame      = meas.newest_frame,
                .centre_age_frames = meas.centre_age_frames,
                .centre_phase      = meas.centre_phase,
                .bpm               = meas.bpm,
            };
            start = esp_timer_get_time();
            bool jumped = tracker_update(tracker, &tracker_meas, &out);
            this_tracker_us += esp_timer_get_time() - start;
            if (jumped) midi_clock_relock(midi, out.phase);
        }

        novelty_us = longest(novelty_us, this_novelty_us);
        tracker_us = longest(tracker_us, this_tracker_us);
        midi_us    = longest(midi_us, this_midi_us);
        frame_us   = longest(frame_us, this_novelty_us + this_tracker_us + this_midi_us);
        this_novelty_us = 0;
        frame++;

        // Another note makes the delay crossfade, its slowest case: two reads per sample
        if (frame % NOTE_FRAMES == 0) {
            fx_delay_set_note(delay, frame / NOTE_FRAMES % 2 ? FX_NOTE_WHOLE : FX_NOTE_EIGHTH);
        }

        // Let the idle task run, or the watchdog complains
        if (frame % TEMPOGRAM_UPDATE_FRAMES == 0) vTaskDelay(1);
    }

    ESP_LOGI(TAG, "longest times: novelty %lld us, tracker %lld us, tempogram %lld us",
             (long long)novelty_us, (long long)tracker_us, (long long)tempogram_us);
    ESP_LOGI(TAG, "longest times: delay %lld us, tremolo %lld us, MIDI clock %lld us",
             (long long)delay_us, (long long)tremolo_us, (long long)midi_us);
    bool block_ok  = check("every block", block_us, BLOCK_SEC);
    bool frame_ok  = check("every frame", frame_us, FRAME_SEC);
    bool update_ok = check("every update", tempogram_us, FRAME_SEC * TEMPOGRAM_UPDATE_FRAMES);

    // Without a beat, the tracker and MIDI clock skip most of their work, and their times
    // mean nothing
    bool followed = following > 0 && ticks > 0;
    ESP_LOGI(TAG, "beat followed: %d updates, %d ticks, at %.1f bpm  %s", following, ticks, (double)out.bpm,
             followed ? "PASS" : "FAIL");

    if (block_ok && frame_ok && update_ok && followed) {
        ESP_LOGI(TAG, "PASS");
    } else {
        ESP_LOGE(TAG, "FAIL");
    }
}
