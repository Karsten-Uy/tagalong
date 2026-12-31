#include "audio_source.h"
#include <math.h>
#include <stdint.h>
#include <string.h>
#include "app_config.h"
#include "driver_audio_in.h"
#include "esp_check.h"
#include "esp_log.h"
#include "esp_partition.h"

#define CLICK_BPM       100.0f
#define CLICK_FREQ_HZ   1000.0f
#define CLICK_AMPLITUDE 0.2f    // quiet on purpose: full scale is 1.0
#define CLICK_TAU_SEC   0.01f   // how fast each click fades out
#define TWO_PI          6.28318531f

#define CLIP_MAGIC      0x50494C43 // "CLIP": tells a recording from empty flash

// The start of the clip partition, written by tools/make_clip.py. The samples follow it
typedef struct {
    uint32_t magic;
    uint32_t sample_rate_hz;
    uint32_t num_samples;
    uint32_t unused;
} clip_header_t;

static const char *TAG = "audio_source";

// The recording. It stays in flash, and is read from there as if it were memory
static const int16_t *clip; // NULL: there is none, so play the click
static int clip_length;     // samples

/**
  Set up the guitar input.

  @return ESP_OK, or an error if the setup fails
 */
static esp_err_t init_guitar(void)
{
    const driver_audio_in_config_t config = {
        .sample_rate_hz  = AUDIO_SAMPLE_RATE_HZ,
        .read_timeout_ms = AUDIO_READ_TIMEOUT_MS,
        .pin             = AUDIO_PIN_GUITAR,
    };
    ESP_RETURN_ON_ERROR(driver_audio_in_init(&config), TAG, "guitar input failed");
    ESP_RETURN_ON_ERROR(driver_audio_in_find_quiet_start(), TAG, "no quiet start");
    ESP_LOGI(TAG, "playing the guitar");
    return ESP_OK;
}

esp_err_t audio_source_init(void)
{
    if (AUDIO_LIVE_INPUT) return init_guitar();

    const esp_partition_t *partition =
        esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, "clip");
    if (partition == NULL) {
        ESP_LOGW(TAG, "no clip partition, playing a click");
        return ESP_OK;
    }

    // Make the whole partition readable through a normal pointer
    const void *start;
    esp_partition_mmap_handle_t handle; // only needed to undo this, which never happens
    esp_err_t err = esp_partition_mmap(partition, 0, partition->size, ESP_PARTITION_MMAP_DATA,
                                       &start, &handle);
    if (err != ESP_OK) return err;

    const clip_header_t *header = start;
    uint32_t room = (partition->size - sizeof(*header)) / sizeof(int16_t);
    if (header->magic != CLIP_MAGIC || header->sample_rate_hz != AUDIO_SAMPLE_RATE_HZ ||
        header->num_samples == 0 || header->num_samples > room) {
        ESP_LOGW(TAG, "no recording in flash (make clip), playing a click");
        return ESP_OK;
    }

    clip = (const int16_t *)(header + 1);
    clip_length = (int)header->num_samples;
    ESP_LOGI(TAG, "playing a recording of %d s", clip_length / AUDIO_SAMPLE_RATE_HZ);
    return ESP_OK;
}

/**
  The next block of the click.

  @param block        Filled with the click
  @param num_samples  Number of samples
 */
static void read_click(float *block, int num_samples)
{
    static int since_click = 0; // samples
    const int click_samples = (int)(60.0f / CLICK_BPM * AUDIO_SAMPLE_RATE_HZ);

    for (int i = 0; i < num_samples; i++) {
        float sec = (float)since_click / AUDIO_SAMPLE_RATE_HZ;
        block[i] = CLICK_AMPLITUDE * expf(-sec / CLICK_TAU_SEC) * sinf(TWO_PI * CLICK_FREQ_HZ * sec);
        if (++since_click == click_samples) since_click = 0;
    }
}

/**
  The next block of the recording, starting again when it ends.

  @param block        Filled with samples, -1 to 1
  @param num_samples  Number of samples
 */
static void read_clip(float *block, int num_samples)
{
    static int cur_read_idx = 0;

    for (int i = 0; i < num_samples; i++) {
        // clip holds -32768 to 32767, and the effects need -1 to 1
        block[i] = clip[cur_read_idx] / 32768.0f;     

        // Move on by one, and back to 0 at clip_length
        cur_read_idx = (cur_read_idx + 1) % clip_length;
    }
}

esp_err_t audio_source_read(float *block, int num_samples)
{
    if (AUDIO_LIVE_INPUT) {
        esp_err_t err = driver_audio_in_read(block, (size_t)num_samples);
        if (err != ESP_OK) {
            // Silence, or the last block would repeat as a buzz
            memset(block, 0, (size_t)num_samples * sizeof(*block));
        }
        return err;
    }

    if (clip != NULL) {
        read_clip(block, num_samples);
    } else {
        read_click(block, num_samples);
    }
    return ESP_OK;
}
