/*

Times the novelty, tempogram and tracker on the board. See README.md for the limits.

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
#include "novelty.h"
#include "tempogram.h"
#include "tracker.h"

#define TEST_FRAMES     2584    // 15 s: the 8 s window fills, the tracker locks, then follows
#define TEST_BPM        100.0f
#define BURST_AMPLITUDE 0.5f
#define BURST_TAU_SEC   0.03f   // how fast each burst fades out
#define LIMIT_FRAC      0.5f    // of the time available; the rest is for the other tasks

#define FRAME_SEC ((float)STFT_HOP_SAMPLES / AUDIO_SAMPLE_RATE_HZ)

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

    ESP_LOGI(TAG, "timing %d frames, this takes a few seconds", TEST_FRAMES);

    // The longest times, in microseconds
    int64_t novelty_us   = 0;
    int64_t tracker_us   = 0;
    int64_t frame_us     = 0; // novelty and tracker together, in the same frame
    int64_t tempogram_us = 0;

    int64_t this_novelty_us = 0; // all the blocks of the current frame
    int     following       = 0; // measurements that came while there was a beat to follow
    tracker_output_t out    = {0};

    for (int frame = 0; frame < TEST_FRAMES;) {
        fill_block();

        float   value;
        int64_t start = esp_timer_get_time();
        bool    ready = novelty_process(novelty, block, AUDIO_BLOCK_SAMPLES, &value);
        this_novelty_us += esp_timer_get_time() - start;
        if (!ready) continue;

        start = esp_timer_get_time();
        tracker_tick(tracker, value, &out);
        int64_t this_tracker_us = esp_timer_get_time() - start;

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
            tracker_update(tracker, &tracker_meas, &out);
            this_tracker_us += esp_timer_get_time() - start;
        }

        novelty_us = longest(novelty_us, this_novelty_us);
        tracker_us = longest(tracker_us, this_tracker_us);
        frame_us   = longest(frame_us, this_novelty_us + this_tracker_us);
        this_novelty_us = 0;
        frame++;

        // Let the idle task run, or the watchdog complains
        if (frame % TEMPOGRAM_UPDATE_FRAMES == 0) vTaskDelay(1);
    }

    ESP_LOGI(TAG, "longest times: novelty %lld us, tracker %lld us, tempogram %lld us",
             (long long)novelty_us, (long long)tracker_us, (long long)tempogram_us);
    bool frame_ok  = check("every frame", frame_us, FRAME_SEC);
    bool update_ok = check("every update", tempogram_us, FRAME_SEC * TEMPOGRAM_UPDATE_FRAMES);

    // Without a beat, the tracker skips most of its work and its time means nothing
    bool followed = following > 0;
    ESP_LOGI(TAG, "beat followed: %d updates, at %.1f bpm  %s", following, (double)out.bpm,
             followed ? "PASS" : "FAIL");

    if (frame_ok && update_ok && followed) {
        ESP_LOGI(TAG, "PASS");
    } else {
        ESP_LOGE(TAG, "FAIL");
    }
}
