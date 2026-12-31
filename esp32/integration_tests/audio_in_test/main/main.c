/*

Plays the guitar through ADC1 straight to the DAC, while ADC2 reads a knob.
See README.md for the wiring and what to expect.

*/

#include <limits.h>
#include <math.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include "app_config.h"
#include "driver_audio.h"
#include "driver_audio_in.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_attr.h"
#include "esp_err.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_system.h"
#include "filter.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "noise_gate.h"
#include "spectrum.h"

#define PIN_GUITAR  AUDIO_PIN_GUITAR
#define PIN_KNOB    CONTROLS_PIN_MIX
#define OUTPUT_GAIN 1.0f // raise it if the guitar is too quiet. The hiss gets louder with it

#define BLOCKS_PER_REPORT (AUDIO_SAMPLE_RATE_HZ / AUDIO_BLOCK_SAMPLES) // about a second

#define GATE_OPEN_DB      -50.0f
#define TREBLE_CUT_HZ     5000.0f  // a guitar amp's speaker plays little above this
#define HISS_ABOVE_HZ     10000.0f // a guitar has almost nothing here, so what is left is hiss
#define CLIPPED_LEVEL     0.9f     // louder than this is at the end of the ADC's range

// As much reading as the pedal does: every pot and the small buttons, several times each
#define KNOB_READS        (5 * 8)
#define KNOB_TASK_CORE     0  // away from the audio
#define KNOB_TASK_PRIORITY 5

#define CAPTURE_SAMPLES   32768 // recorded for finding pitches, about 0.7 s
#define MAX_TONES         8
#define SPIKE_LEVEL       5.0f  // times the average level

// Looking for a quiet start: how much the DAC's clocks leak into the ADC depends on the moments at
// which the ADC takes its readings, and those are different after every start
#define START_TRIES       20   // to see how much the hiss differs
#define START_EXTRA_TRIES 60   // to find a start as quiet as the best of START_TRIES
#define START_NEAR_BEST   1.2f // times the lowest hiss: close enough
#define START_SKIP_BLOCKS 8    // let the filter settle
#define START_BLOCKS      32   // about 0.1 s

// Ways to run the test, to compare the hiss of any start with that of a quiet start
static const struct {
    const char *name;
    bool quiet_start;
    int  reports; // how long to run it, about a second each
} setups[] = {
    {"1: ANY START", false, 12},
    {"2: QUIET START", true, 12},
};
#define SETUP_COUNT (sizeof(setups) / sizeof(setups[0]))

// Which of setups to use. This memory survives a restart, but holds anything after power-on
static RTC_NOINIT_ATTR unsigned setup_idx;

typedef struct {
    float    peak;         // the loudest sample, 1 is full scale
    float    rms;          // the average level
    float    hiss;         // the average level above HISS_ABOVE_HZ
    float    gate_level;   // the loudest that the noise gate measured
    unsigned loud_samples; // above CLIPPED_LEVEL
    unsigned failed_reads; // since the start
} report_t;

static const char *TAG = "audio_in_test";

static float block[AUDIO_BLOCK_SAMPLES];
static filter_t treble_cut, hiss_only;
static QueueHandle_t reports;

typedef struct {
    int      lowest_mv; // since the last report
    int      highest_mv;
    unsigned failed_reads; // since the start
} knob_report_t;

static QueueHandle_t knob_reports;

// A recording of the input. main clears capture_full to start it, and the audio task sets it at the
// end. It is only made at the end of a setup, because finding pitches adds noise to the input
static float *capture;
static float *work; // as long as capture
static int capture_length;
static atomic_bool capture_full = true;

/**
  Plays the input and measures its level.

  @param arg  Not used
 */
static void audio_task(void *arg)
{
    (void)arg;
    report_t report = {0};
    float sum_squares = 0.0f;
    float hiss_squares = 0.0f;
    int blocks = 0;

    while (1) {
        if (driver_audio_in_read(block, AUDIO_BLOCK_SAMPLES) != ESP_OK) {
            report.failed_reads++;
            for (int i = 0; i < AUDIO_BLOCK_SAMPLES; i++) block[i] = 0.0f;
        }

        for (int i = 0; i < AUDIO_BLOCK_SAMPLES; i++) {
            report.peak = fmaxf(report.peak, fabsf(block[i]));
            sum_squares += block[i] * block[i];
            if (fabsf(block[i]) > CLIPPED_LEVEL) report.loud_samples++;
            float hiss = filter_process(&hiss_only, block[i]);
            hiss_squares += hiss * hiss;
            if (!atomic_load(&capture_full)) {
                capture[capture_length++] = block[i];
                if (capture_length == CAPTURE_SAMPLES) {
                    capture_length = 0;
                    atomic_store(&capture_full, true);
                }
            }
            block[i] = OUTPUT_GAIN * filter_process(&treble_cut, block[i]);
        }
        noise_gate_process(block, AUDIO_BLOCK_SAMPLES);
        report.gate_level = fmaxf(report.gate_level, noise_gate_level());
        ESP_ERROR_CHECK(driver_audio_write(block, block, AUDIO_BLOCK_SAMPLES));

        if (++blocks == BLOCKS_PER_REPORT) {
            report.rms = sqrtf(sum_squares / (BLOCKS_PER_REPORT * AUDIO_BLOCK_SAMPLES));
            report.hiss = sqrtf(hiss_squares / (BLOCKS_PER_REPORT * AUDIO_BLOCK_SAMPLES));
            xQueueOverwrite(reports, &report);
            report.peak = 0.0f;
            report.loud_samples = 0;
            hiss_squares = 0.0f;
            report.gate_level = 0.0f;
            sum_squares = 0.0f;
            blocks = 0;
        }
    }
}

/**
  Reads the knob on ADC2 as often as the pedal reads its controls.

  @param arg  Not used
 */
static void knob_task(void *arg)
{
    (void)arg;
    adc_unit_t unit;
    adc_channel_t channel;
    ESP_ERROR_CHECK(adc_oneshot_io_to_channel(PIN_KNOB, &unit, &channel));

    adc_oneshot_unit_handle_t adc;
    const adc_oneshot_unit_init_cfg_t unit_cfg = {.unit_id = unit};
    ESP_ERROR_CHECK(adc_oneshot_new_unit(&unit_cfg, &adc));
    const adc_oneshot_chan_cfg_t channel_cfg = {
        .atten    = ADC_ATTEN_DB_12, // the widest range, 0 to 3.1 V
        .bitwidth = ADC_BITWIDTH_DEFAULT,
    };
    ESP_ERROR_CHECK(adc_oneshot_config_channel(adc, channel, &channel_cfg));

    adc_cali_handle_t to_mv;
    const adc_cali_curve_fitting_config_t cali_cfg = {
        .unit_id  = unit,
        .atten    = ADC_ATTEN_DB_12,
        .bitwidth = ADC_BITWIDTH_DEFAULT,
    };
    ESP_ERROR_CHECK(adc_cali_create_scheme_curve_fitting(&cali_cfg, &to_mv));

    knob_report_t report = {.lowest_mv = INT_MAX};
    int rounds = 0;
    TickType_t woke = xTaskGetTickCount();
    while (1) {
        int sum = 0;
        int good_reads = 0;
        for (int i = 0; i < KNOB_READS; i++) {
            int mv = 0;
            if (adc_oneshot_get_calibrated_result(adc, to_mv, channel, &mv) == ESP_OK) {
                sum += mv;
                good_reads++;
            } else {
                report.failed_reads++;
            }
        }
        if (good_reads > 0) {
            int mv = sum / good_reads;
            if (mv < report.lowest_mv) report.lowest_mv = mv;
            if (mv > report.highest_mv) report.highest_mv = mv;
        }

        if (++rounds == 1000 / CONTROLS_READ_MS) { // about a second
            xQueueOverwrite(knob_reports, &report);
            report.lowest_mv = INT_MAX;
            report.highest_mv = 0;
            rounds = 0;
        }
        xTaskDelayUntil(&woke, pdMS_TO_TICKS(CONTROLS_READ_MS));
    }
}

/**
  A level in decibels.

  @param level  1 is full scale
  @return 0 for full scale, and lower for quieter
 */
static double to_db(float level)
{
    return (double)(20.0f * log10f(fmaxf(level, 1e-6f)));
}

/**
  Measure the hiss right now. The DAC plays silence.

  @return The average level above HISS_ABOVE_HZ, where 1 is full scale
 */
static float measure_hiss(void)
{
    float sum_squares = 0.0f;
    for (int b = 0; b < START_SKIP_BLOCKS + START_BLOCKS; b++) {
        ESP_ERROR_CHECK(driver_audio_in_read(block, AUDIO_BLOCK_SAMPLES));
        for (int i = 0; i < AUDIO_BLOCK_SAMPLES; i++) {
            float hiss = filter_process(&hiss_only, block[i]);
            if (b >= START_SKIP_BLOCKS) sum_squares += hiss * hiss;
        }
    }
    return sqrtf(sum_squares / (START_BLOCKS * AUDIO_BLOCK_SAMPLES));
}

/**
  Restart the input until its hiss is low, and print the hiss of every start.
 */
static void find_quiet_start(void)
{
    static float tries[START_TRIES];
    float best = INFINITY;
    for (int i = 0; i < START_TRIES; i++) {
        ESP_ERROR_CHECK(driver_audio_in_restart());
        tries[i] = measure_hiss();
        best = fminf(best, tries[i]);
    }

    // The best one cannot be brought back, so look for another that is about as good
    float hiss = tries[START_TRIES - 1];
    int extra = 0;
    while (hiss > START_NEAR_BEST * best && extra < START_EXTRA_TRIES) {
        ESP_ERROR_CHECK(driver_audio_in_restart());
        hiss = measure_hiss();
        extra++;
    }

    // Only print now, because printing could add noise
    printf("\nHiss of each start, in dB:");
    for (int i = 0; i < START_TRIES; i++) printf(" %.0f", to_db(tries[i]));
    printf("\nBest %.1f dB, using %.1f dB after %d more\n", to_db(best), to_db(hiss), extra);
}

void app_main(void)
{
    // Start with the first setup, unless this is the restart at the end of this function
    if (esp_reset_reason() != ESP_RST_SW || setup_idx >= SETUP_COUNT) setup_idx = 0;
    const int sample_rate_hz = AUDIO_SAMPLE_RATE_HZ;

    const driver_audio_config_t out_cfg = {
        .sample_rate_hz   = sample_rate_hz,
        .block_samples    = AUDIO_BLOCK_SAMPLES,
        .dma_blocks       = AUDIO_DMA_BLOCKS,
        .auto_clear       = AUDIO_AUTO_CLEAR,
        .write_timeout_ms = AUDIO_WRITE_TIMEOUT_MS,
        .pin_bclk         = AUDIO_PIN_BCLK,
        .pin_lrck         = AUDIO_PIN_LRCK,
        .pin_dout         = AUDIO_PIN_DOUT,
    };
    ESP_ERROR_CHECK(driver_audio_init(&out_cfg));

    const driver_audio_in_config_t in_cfg = {
        .sample_rate_hz  = sample_rate_hz,
        .read_timeout_ms = AUDIO_READ_TIMEOUT_MS,
        .pin             = PIN_GUITAR,
    };
    ESP_ERROR_CHECK(driver_audio_in_init(&in_cfg));

    noise_gate_reset((float)sample_rate_hz, powf(10.0f, GATE_OPEN_DB / 20.0f));
    filter_init_lowpass(&treble_cut, TREBLE_CUT_HZ, (float)sample_rate_hz);
    filter_init_highpass(&hiss_only, HISS_ABOVE_HZ, (float)sample_rate_hz);

    if (setups[setup_idx].quiet_start) find_quiet_start();

    // Internal memory, because writing to the external memory adds noise to the input
    capture = heap_caps_malloc(CAPTURE_SAMPLES * sizeof(float), MALLOC_CAP_INTERNAL);
    work = malloc(CAPTURE_SAMPLES * sizeof(float));
    ESP_ERROR_CHECK(capture != NULL && work != NULL ? ESP_OK : ESP_ERR_NO_MEM);

    reports = xQueueCreate(1, sizeof(report_t));
    ESP_ERROR_CHECK(reports != NULL ? ESP_OK : ESP_ERR_NO_MEM);
    BaseType_t ok = xTaskCreatePinnedToCore(audio_task, "audio", AUDIO_TASK_STACK_BYTES, NULL,
                                            AUDIO_TASK_PRIORITY, NULL, AUDIO_TASK_CORE);
    ESP_ERROR_CHECK(ok == pdPASS ? ESP_OK : ESP_ERR_NO_MEM);
    knob_reports = xQueueCreate(1, sizeof(knob_report_t));
    ESP_ERROR_CHECK(knob_reports != NULL ? ESP_OK : ESP_ERR_NO_MEM);
    ok = xTaskCreatePinnedToCore(knob_task, "knob", AUDIO_TASK_STACK_BYTES, NULL,
                                 KNOB_TASK_PRIORITY, NULL, KNOB_TASK_CORE);
    ESP_ERROR_CHECK(ok == pdPASS ? ESP_OK : ESP_ERR_NO_MEM);
    printf("\n>>> SETUP %s <<<\n\n", setups[setup_idx].name);

    // Printing is slow, so it is kept out of the audio task
    report_t report;
    for (int i = 0; i < setups[setup_idx].reports; i++) {
        xQueueReceive(reports, &report, portMAX_DELAY);
        ESP_LOGI(TAG, "peak %.1f dB, average %.1f dB, hiss %.1f dB, failed reads %u%s",
                 to_db(report.peak), to_db(report.rms), to_db(report.hiss), report.failed_reads,
                 report.loud_samples > 0 ? "  CLIPPING" : "");
        printf("    gate measures up to %.1f dB, opens at %.1f dB\n", to_db(report.gate_level),
               (double)GATE_OPEN_DB);
        knob_report_t knob;
        if (xQueueReceive(knob_reports, &knob, 0) == pdTRUE) {
            if (knob.lowest_mv > knob.highest_mv) {
                printf("    knob: no reading, failed reads %u\n", knob.failed_reads);
            } else {
                printf("    knob %d to %d mV, failed reads %u\n", knob.lowest_mv, knob.highest_mv,
                       knob.failed_reads);
            }
        }
    }

    // Record the input, then look for pitches in it
    atomic_store(&capture_full, false);
    while (!atomic_load(&capture_full)) vTaskDelay(1);
    float rate = spectrum_spike_rate(capture, CAPTURE_SAMPLES, (float)sample_rate_hz,
                                     SPIKE_LEVEL * report.rms);
    tone_t tones[MAX_TONES];
    int found = spectrum_find_tones(capture, work, CAPTURE_SAMPLES, (float)sample_rate_hz, tones,
                                    MAX_TONES);
    printf("    spikes: %.0f a second\n    strongest:", (double)rate);
    for (int t = 0; t < found; t++) {
        printf("  %.0f Hz %.0f dB", (double)tones[t].freq_hz, to_db(tones[t].rms));
    }
    printf("\n");
    fflush(stdout);
    vTaskDelay(pdMS_TO_TICKS(100)); // let the text out

    // Restart with the next setup, as the drivers can only be set up once
    setup_idx = (setup_idx + 1) % SETUP_COUNT;
    esp_restart();
}
