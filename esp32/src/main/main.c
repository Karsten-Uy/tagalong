/*

Main orchestrator file, should only be for connecting apps and setup, no
real logic should be here

*/

#include "app_config.h"
#include "driver_audio.h"
#include "esp_err.h"
#include "tasks.h"

// Static, because the tasks use it for as long as they run
static task_links_t links;

void app_main(void) {                             // ESP-IDF starts here

    // ---------------------------------------------
    // General Initialization
    driver_audio_config_t driver_audio_cfg = {
        .sample_rate_hz = AUDIO_SAMPLE_RATE_HZ,
        .block_samples  = AUDIO_BLOCK_SAMPLES,
        .dma_blocks     = AUDIO_DMA_BLOCKS,
        .auto_clear     = AUDIO_AUTO_CLEAR,
        .write_timeout_ms = AUDIO_WRITE_TIMEOUT_MS,
        .pin_bclk       = AUDIO_PIN_BCLK,
        .pin_lrck       = AUDIO_PIN_LRCK,
        .pin_dout       = AUDIO_PIN_DOUT,
    };
    ESP_ERROR_CHECK(driver_audio_init(&driver_audio_cfg));

    // ---------------------------------------------
    // Tasks
    // TODO: tasks_create_links, then start the tempogram, the novelty and the audio, in that
    // order. Put each in ESP_ERROR_CHECK, which restarts the board if one fails
    (void)links;

    // TODO: once a second, log the newest tempo (xQueuePeek on links.tempo) and the three
    // counts. Logging is slow, so it belongs here, at the lowest priority, not in a task
}
