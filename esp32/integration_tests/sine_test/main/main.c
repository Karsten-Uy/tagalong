/*

Plays a steady sine through driver_audio. See README.md for what to expect.

*/

#include <math.h>
#include "app_config.h"
#include "driver_audio.h"
#include "esp_err.h"
#include "esp_log.h"

#define SINE_FREQ_HZ    440.0f
#define SINE_AMPLITUDE  0.1f   // quiet on purpose: full scale is 1.0
#define TWO_PI          6.28318531f

static const char *TAG = "sine_test";

static float block[AUDIO_BLOCK_SAMPLES];

void app_main(void)
{
    driver_audio_config_t driver_audio_cfg = {
        .sample_rate_hz   = AUDIO_SAMPLE_RATE_HZ,
        .block_samples    = AUDIO_BLOCK_SAMPLES,
        .dma_blocks       = AUDIO_DMA_BLOCKS,
        .auto_clear       = AUDIO_AUTO_CLEAR,
        .write_timeout_ms = AUDIO_WRITE_TIMEOUT_MS,
        .pin_bclk         = AUDIO_PIN_BCLK,
        .pin_lrck         = AUDIO_PIN_LRCK,
        .pin_dout         = AUDIO_PIN_DOUT,
    };
    ESP_ERROR_CHECK(driver_audio_init(&driver_audio_cfg));
    ESP_LOGI(TAG, "playing %.0f Hz", (double)SINE_FREQ_HZ);

    const float phase_step = TWO_PI * SINE_FREQ_HZ / AUDIO_SAMPLE_RATE_HZ;
    float phase = 0.0f;  // kept between blocks, otherwise every block edge clicks

    while (1) {
        for (int i = 0; i < AUDIO_BLOCK_SAMPLES; i++) {
            block[i] = SINE_AMPLITUDE * sinf(phase);
            phase += phase_step;
            if (phase >= TWO_PI) phase -= TWO_PI;
        }

        // Waits for room in the DMA queue, so the loop needs no delay
        ESP_ERROR_CHECK(driver_audio_write(block, block, AUDIO_BLOCK_SAMPLES));
    }
}
