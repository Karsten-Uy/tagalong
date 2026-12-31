#include "driver_audio_in.h"
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include "esp_adc/adc_continuous.h"
#include "esp_check.h"
#include "esp_log.h"
#include "soc/soc_caps.h"

#define ADC_RATE_HZ     SOC_ADC_SAMPLE_FREQ_THRES_HIGH // as fast as it goes: averages out more hiss
#define ADC_MIDDLE      2048.0f // half of the ADC's range
#define FRAME_READINGS  64      // readings that arrive together
#define FRAME_BYTES     (FRAME_READINGS * SOC_ADC_DIGI_RESULT_BYTES)
#define STORE_FRAMES    8       // frames kept while nobody reads
#define SKIP_READINGS   416     // about 5 ms. The first readings after a start can be far off
#define REST_CUTOFF_HZ  5.0f    // changes slower than this are not sound
#define TWO_PI          6.28318531f

#define START_TRIES       12   // starts to learn from how quiet it can get
#define START_EXTRA_TRIES 30   // starts to look for one that is as quiet as that
#define START_NEAR_BEST   1.2f // times the lowest hiss: close enough
#define START_SAMPLES     1280 // measured in each start, about 30 ms

static const char *TAG = "driver_audio_in";

static adc_continuous_handle_t adc;
static adc_channel_t adc_channel;
static int read_timeout_ms;

// Readings from the ADC that are not used yet
static adc_digi_output_data_t frame[FRAME_READINGS];
static int frame_length; // readings in frame
static int frame_idx;    // the next one to use
static int skip_left;    // readings still to throw away after a start

// Going from ADC_RATE_HZ to the audio rate
static float readings_per_sample; // not a whole number
static float reading;             // the newest reading, without spikes
static float reading_left;        // how much of it is not used yet, 0 to 1

// The two readings before the newest one, to tell a spike from sound
static float previous;
static float before_previous;

// The voltage the input rests at, in ADC steps
static float rest;
static float rest_step; // how fast rest follows the input
static bool  rest_known;

/**
  Forget all earlier readings and start the ADC.

  @return ESP_OK, or an error if it did not start
 */
static esp_err_t start_adc(void)
{
    frame_length = 0;
    frame_idx = 0;
    skip_left = SKIP_READINGS;
    reading_left = 0.0f;
    rest_known = false;
    return adc_continuous_start(adc);
}

esp_err_t driver_audio_in_init(const driver_audio_in_config_t *config)
{
    ESP_RETURN_ON_FALSE(config->sample_rate_hz > 0 && config->sample_rate_hz <= ADC_RATE_HZ,
                        ESP_ERR_INVALID_ARG, TAG, "bad sample_rate_hz");
    ESP_RETURN_ON_FALSE(config->read_timeout_ms >= 10, ESP_ERR_INVALID_ARG, TAG,
                        "bad read_timeout_ms");

    adc_unit_t unit;
    ESP_RETURN_ON_ERROR(adc_continuous_io_to_channel(config->pin, &unit, &adc_channel), TAG,
                        "GPIO %d is not analog", config->pin);
    ESP_RETURN_ON_FALSE(unit == ADC_UNIT_1, ESP_ERR_INVALID_ARG, TAG, "GPIO %d is not on ADC1",
                        config->pin);

    read_timeout_ms = config->read_timeout_ms;
    readings_per_sample = (float)ADC_RATE_HZ / (float)config->sample_rate_hz;

    // A rate such as 41667 Hz stands for exactly half of the ADC's rate, but both are rounded to
    // whole Hz. Without this, readings would slowly pile up
    float whole = roundf(readings_per_sample);
    if (fabsf(readings_per_sample - whole) < 0.001f) readings_per_sample = whole;
    rest_step = TWO_PI * REST_CUTOFF_HZ / (float)config->sample_rate_hz;

    const adc_continuous_handle_cfg_t handle_cfg = {
        .max_store_buf_size = STORE_FRAMES * FRAME_BYTES,
        .conv_frame_size    = FRAME_BYTES,
        .flags.flush_pool   = true, // when full, drop the old readings: a click, but no extra delay
    };
    ESP_RETURN_ON_ERROR(adc_continuous_new_handle(&handle_cfg, &adc), TAG, "ADC setup failed");

    adc_digi_pattern_config_t pattern = {
        .atten     = ADC_ATTEN_DB_12, // the widest range, 0 to 3.1 V
        .channel   = adc_channel,
        .unit      = ADC_UNIT_1,
        .bit_width = SOC_ADC_DIGI_MAX_BITWIDTH,
    };
    const adc_continuous_config_t adc_cfg = {
        .pattern_num    = 1,
        .adc_pattern    = &pattern,
        .sample_freq_hz = ADC_RATE_HZ,
        .conv_mode      = ADC_CONV_SINGLE_UNIT_1,
    };
    ESP_RETURN_ON_ERROR(adc_continuous_config(adc, &adc_cfg), TAG, "ADC config failed");
    return start_adc();
}

esp_err_t driver_audio_in_restart(void)
{
    ESP_RETURN_ON_FALSE(adc != NULL, ESP_ERR_INVALID_STATE, TAG, "not set up");
    ESP_RETURN_ON_ERROR(adc_continuous_stop(adc), TAG, "ADC stop failed");
    ESP_RETURN_ON_ERROR(adc_continuous_flush_pool(adc), TAG, "ADC flush failed");
    return start_adc();
}

/**
  The middle one of three values. A single value far away from the others is never the middle one.

  @param a  First value
  @param b  Second value
  @param c  Third value
  @return The middle value
 */
static float middle_of(float a, float b, float c)
{
    return fmaxf(fminf(a, b), fminf(fmaxf(a, b), c));
}

/**
  Get the next reading into reading, waiting for more when frame is used up. A spike of one reading
  is left out.

  @return ESP_OK, or an error if no reading arrived in time
 */
static esp_err_t next_reading(void)
{
    while (1) {
        if (frame_idx == frame_length) {
            uint32_t bytes = 0;
            frame_idx = 0;
            frame_length = 0;
            esp_err_t err = adc_continuous_read(adc, (uint8_t *)frame, sizeof(frame), &bytes,
                                                (uint32_t)read_timeout_ms);
            if (err != ESP_OK) return err;
            frame_length = (int)(bytes / sizeof(frame[0]));
            continue;
        }

        // The ADC marks a bad reading with a channel that does not exist. Skip those
        adc_digi_output_data_t newest = frame[frame_idx++];
        if (newest.type2.channel == adc_channel) {
            if (skip_left > 0) {
                skip_left--;
                continue;
            }
            float value = (float)newest.type2.data;
            if (!rest_known) before_previous = previous = value; // the first one: not from 0
            reading = middle_of(before_previous, previous, value);
            before_previous = previous;
            previous = value;
            return ESP_OK;
        }
    }
}

esp_err_t driver_audio_in_read(float *block, size_t num_samples)
{
    for (size_t i = 0; i < num_samples; i++) {
        // Each sample is the average of the readings taken during it. It covers
        // readings_per_sample of them, so the last one is often split with the next sample
        float needed = readings_per_sample;
        float sum = 0.0f;
        while (needed > 0.0f) {
            if (reading_left <= 0.0f) {
                esp_err_t err = next_reading();
                if (err != ESP_OK) return err;
                reading_left = 1.0f;
            }
            float part = needed < reading_left ? needed : reading_left;
            sum += part * reading;
            needed -= part;
            reading_left -= part;
        }
        float sample = sum / readings_per_sample;

        // The input rests at about half of the supply, not at 0. Follow that slowly and take it off
        if (!rest_known) {
            rest = sample;
            rest_known = true;
        }
        rest += rest_step * (sample - rest);
        block[i] = (sample - rest) / ADC_MIDDLE;
    }
    return ESP_OK;
}

/**
  Restart the input and measure its hiss.

  @param hiss  Filled with the level. Only good for comparing it with another start
  @return ESP_OK, or an error if the input stopped
 */
static esp_err_t try_start(float *hiss)
{
    ESP_RETURN_ON_ERROR(driver_audio_in_restart(), TAG, "restart failed");

    float before_last = 0.0f, last = 0.0f, sum_squares = 0.0f;
    for (int i = 0; i < START_SAMPLES; i++) {
        float sample;
        ESP_RETURN_ON_ERROR(driver_audio_in_read(&sample, 1), TAG, "no input");

        // How much the line through the last three samples bends. Hum and notes change slowly, so
        // for them this is almost 0, and what is left is hiss
        float bend = sample - 2.0f * last + before_last;
        if (i >= 2) sum_squares += bend * bend;
        before_last = last;
        last = sample;
    }
    *hiss = sqrtf(sum_squares / (START_SAMPLES - 2));
    return ESP_OK;
}

esp_err_t driver_audio_in_find_quiet_start(void)
{
    float hiss = 0.0f;
    float best = INFINITY;
    for (int i = 0; i < START_TRIES; i++) {
        ESP_RETURN_ON_ERROR(try_start(&hiss), TAG, "start %d failed", i);
        best = fminf(best, hiss);
    }

    // The best start cannot be brought back, so look for another one that is about as quiet
    int extra = 0;
    while (hiss > START_NEAR_BEST * best && extra < START_EXTRA_TRIES) {
        ESP_RETURN_ON_ERROR(try_start(&hiss), TAG, "extra start %d failed", extra);
        extra++;
    }
    ESP_LOGI(TAG, "hiss is %.2f times the best start, after %d starts", (double)(hiss / best),
             START_TRIES + extra);
    return ESP_OK;
}
