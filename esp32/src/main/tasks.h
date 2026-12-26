#pragma once
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/stream_buffer.h"

/*
  The tasks, and what they pass to each other:

    audio ──blocks──> novelty ──frames──> tempogram
    (core 1)          + tracker <──measurements──
                         └──tempo──> anyone who needs the beat

  Each task owns its components, and nothing else touches them. Tasks only share
  copies, through the links below. No task ever waits to send: if there is no room,
  the data is dropped and counted.
*/

// One frame, from the novelty task to the tempogram task
typedef struct {
    float novelty;
    bool  reset; // true: nobody is playing, so forget the old section before this frame
} novelty_frame_t;

typedef struct {
    StreamBufferHandle_t blocks;       // float samples, one block at a time
    QueueHandle_t        frames;       // novelty_frame_t
    QueueHandle_t        measurements; // tracker_measurement_t, only the newest
    QueueHandle_t        tempo;        // tracker_output_t, only the newest. Read it with
                                       // xQueuePeek, which leaves it there for the others

    // Counts since start-up. All should stay 0
    atomic_uint dropped_blocks; // the novelty task fell behind
    atomic_uint dropped_frames; // the tempogram task fell behind
    atomic_uint failed_writes;  // the audio output stopped
} task_links_t;

/**
  Create the links. Call once, before starting any task.

  @param links  Must stay valid for as long as the tasks run
  @return ESP_OK, or ESP_ERR_NO_MEM
 */
esp_err_t tasks_create_links(task_links_t *links);

/**
  Create a task's components, then start it. Start the audio task last, so that the
  others are ready for its first block.

  @param links  From tasks_create_links
  @return ESP_OK, ESP_ERR_INVALID_ARG if a component refused its settings, or
          ESP_ERR_NO_MEM
 */
esp_err_t task_tempogram_start(task_links_t *links);
esp_err_t task_novelty_start(task_links_t *links);
esp_err_t task_audio_start(task_links_t *links); // needs driver_audio_init first
