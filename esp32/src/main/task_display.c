#include "app_config.h"
#include "controls_display.h"
#include "driver_display.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "tasks.h"
#include "tracker.h"

/**
  Shows the tempo and the player's changes on the display. It has its own task with a low
  priority, because sending a text takes longer than the time between two reads of the switches.

  @param arg  The task_links_t
 */
static void display_task(void *arg)
{
    task_links_t *links = arg;

    // Outside the loop: display remembers the last round, and a peek at an empty link leaves the
    // other two as they are
    controls_display_t display = {0};
    tracker_output_t tracked = {0};
    pedal_settings_t settings = {0};

    // Without settings, the starting tempo would be 0
    xQueuePeek(links->settings, &settings, portMAX_DELAY);

    while (1) {
        // The newest settings and tempo, without waiting for them
        xQueuePeek(links->settings, &settings, 0);
        xQueuePeek(links->tempo, &tracked, 0);

        // Without a beat, the tracker's bpm means nothing, so use 0
        controls_display_input_t input = {
            .held = settings.beat.held,
            .held_bpm = settings.beat.held_bpm,
            .tracked_bpm = tracked.active ? tracked.bpm : 0.0f,
            .start_bpm = settings.beat.start_bpm,
            .output_mixed = settings.output_mixed,
            .sets_output = settings.volume_sets_output,
            .output_db = settings.output_db,
            .tremolo_first = settings.tremolo_first,
            .clip_count = atomic_load(&links->clipped_blocks),
        };

        uint32_t now_ms = (uint32_t)(esp_timer_get_time() / 1000);
        char text[CONTROLS_DISPLAY_TEXT_SIZE];
        controls_display_update(&display, now_ms, &input, text);

        // This sends nothing if the text is the same as last time. If the display does not answer,
        // wait longer, or a loose wire fills the log
        if (driver_display_show(text) != ESP_OK) {
            vTaskDelay(pdMS_TO_TICKS(DISPLAY_RETRY_MS));
        }

        vTaskDelay(pdMS_TO_TICKS(DISPLAY_UPDATE_MS));
    }
}

esp_err_t task_display_start(task_links_t *links)
{
    BaseType_t ok = xTaskCreatePinnedToCore(display_task, "display", DISPLAY_TASK_STACK_BYTES,
                                            links, DISPLAY_TASK_PRIORITY, NULL, DISPLAY_TASK_CORE);
    return ok == pdPASS ? ESP_OK : ESP_ERR_NO_MEM;
}
