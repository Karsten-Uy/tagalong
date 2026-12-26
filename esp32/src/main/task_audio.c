#include "app_config.h"
#include "audio_source.h"
#include "driver_audio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "tasks.h"

// Audio block, only used in this file
static float block[AUDIO_BLOCK_SAMPLES];

/**
  Plays the audio, and passes a copy of each block to the novelty task.

  @param arg  The task_links_t
 */
static void audio_task(void *arg)
{
    task_links_t *links = arg;

    while (1) {
        // Get the next block of audio
        audio_source_read(block, AUDIO_BLOCK_SAMPLES);

        // Only send whole blocks, or every later one would be cut in the wrong place
        if (xStreamBufferSpacesAvailable(links->blocks) >= sizeof(block)) {
            xStreamBufferSend(links->blocks, block, sizeof(block), 0);
        } else {
            atomic_fetch_add(&links->dropped_blocks, 1);
        }

        // Waits for room in the output, which sets the pace of this loop
        if (driver_audio_write(block, AUDIO_BLOCK_SAMPLES) != ESP_OK) {
            atomic_fetch_add(&links->failed_writes, 1);

            // The write is what makes this loop sleep. If it fails, it may return at once, and
            // the loop would then use up this whole core. A dropped block needs no delay, because
            // the write still comes after it, and a delay there could cause a gap in the sound
            vTaskDelay(1);
        }
    }
}

esp_err_t task_audio_start(task_links_t *links)
{
    // Create the task
    BaseType_t ok = xTaskCreatePinnedToCore(
        audio_task,
        "audio",
        AUDIO_TASK_STACK_BYTES,
        links,
        AUDIO_TASK_PRIORITY,
        NULL,
        AUDIO_TASK_CORE);
    return ok == pdPASS ? ESP_OK : ESP_ERR_NO_MEM;
}
