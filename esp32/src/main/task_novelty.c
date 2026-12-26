#include "app_config.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "novelty.h"
#include "tasks.h"
#include "tracker.h"

// TODO: delete this line once everything below is used
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wunused-variable"

// Only this task uses these
static novelty_t *novelty;
static tracker_t *tracker;

/**
  Everything that happens once per frame: move the beat along, pass the frame on to
  the tempogram, and correct the beat if there is a new measurement.

  @param links  The links
  @param value  This frame's novelty value
 */
static void process_frame(task_links_t *links, float value)
{
    // TODO, in this order:
    //   1. tracker_tick
    //   2. send a novelty_frame_t to links->frames, without waiting. reset is true on every
    //      TEMPOGRAM_UPDATE_FRAMES-th frame, from frame 0, if the state is TRACKER_SILENT.
    //      If the queue is full, add 1 to dropped_frames
    //   3. if links->measurements has one, tracker_update. Do not wait for it
    //   4. put the output in links->tempo with xQueueOverwrite
    (void)links, (void)value;
}

/**
  Turns blocks of audio into novelty, and calls process_frame for each value.

  @param arg  The task_links_t
 */
static void novelty_task(void *arg)
{
    // TODO: forever: wait for a whole block from links->blocks (portMAX_DELAY sleeps until
    // there is one), give it to novelty_process, and call process_frame if it gave a value
    (void)arg;
    vTaskDelete(NULL); // a task must never return. Delete this line once the loop is there
}

esp_err_t task_novelty_start(task_links_t *links)
{
    // TODO: create the novelty and the tracker from app_config.h. If either is NULL, return
    // ESP_ERR_INVALID_ARG

    // TODO: create the task, with the NOVELTY_TASK_ settings
    (void)links;
    return ESP_FAIL;
}
