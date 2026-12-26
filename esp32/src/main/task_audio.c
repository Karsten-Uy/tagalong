#include "app_config.h"
#include "audio_source.h"
#include "driver_audio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "tasks.h"

// TODO: delete this line once task_audio_start uses audio_task
#pragma GCC diagnostic ignored "-Wunused-function"

/**
  Plays the audio, and passes a copy of each block to the novelty task.

  Hard deadline: one block (2.9 ms). No logging, no memory allocation and no waiting
  in here, other than for the output.

  @param arg  The task_links_t
 */
static void audio_task(void *arg)
{
    // TODO: forever:
    //   1. get a block from audio_source_read
    //   2. send it to links->blocks without waiting. If there is no room for a whole block,
    //      send nothing and add 1 to dropped_blocks
    //   3. play it with driver_audio_write, which waits for room and so sets the pace. If it
    //      fails, add 1 to failed_writes and vTaskDelay(1), as an error can return at once
    //
    // Make the block static, so that it is not on the task's stack
    (void)arg;
    vTaskDelete(NULL); // a task must never return. Delete this line once the loop is there
}

esp_err_t task_audio_start(task_links_t *links)
{
    // TODO: xTaskCreatePinnedToCore, with the AUDIO_TASK_ settings and links as the argument.
    // It returns pdPASS if it worked
    (void)links;
    return ESP_FAIL;
}
