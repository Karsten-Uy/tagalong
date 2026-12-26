#include "app_config.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "tasks.h"
#include "tempogram.h"
#include "tracker.h"

// Tempogram pointer used only in this file
static tempogram_t *tempogram;

/**
  Measures the tempo, and passes each measurement to the novelty task.

  Every TEMPOGRAM_UPDATE_FRAMES this takes about 15 ms. The novelty task has a higher
  priority, so it interrupts this one and the beat keeps going.

  @param arg  The task_links_t
 */
static void tempogram_task(void *arg)
{
    task_links_t *links = arg;

    while (1) {

        // Sleep until the novelty task sends a frame
        novelty_frame_t frame;
        xQueueReceive(links->frames, &frame, portMAX_DELAY);

        // If frame.reset, reset the tempogram
        if (frame.reset) {
            tempogram_reset(tempogram);
        }

        // Process the new novelty data
        tempogram_measurement_t meas;
        bool have_measurement = tempogram_process(tempogram, frame.novelty, &meas);

        // If there is a valid measurement put it in the queue for the novelty task,
        // which corrects the tracker with it
        if (have_measurement) {
            tracker_measurement_t tracker_meas = {
                .newest_frame      = meas.newest_frame,
                .centre_age_frames = meas.centre_age_frames,
                .centre_phase      = meas.centre_phase,
                .bpm               = meas.bpm
            };
            xQueueOverwrite(links->measurements, &tracker_meas);
        }        
    }
}

esp_err_t task_tempogram_start(task_links_t *links)
{
    // Set tempogram configs
    tempogram_config_t tempogram_config = {
        .frame_sec     = (float)STFT_HOP_SAMPLES / AUDIO_SAMPLE_RATE_HZ,
        .update_frames = TEMPOGRAM_UPDATE_FRAMES,
        .tempo_min_bpm = TEMPO_MIN_BPM,
        .tempo_max_bpm = TEMPO_MAX_BPM,
    };

    // Create a tempogram
    tempogram = tempogram_create(&tempogram_config);
    if (tempogram == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    BaseType_t ok = xTaskCreatePinnedToCore(
        tempogram_task,              // the function to run
        "tempogram",                 // a name, for error messages
        TEMPOGRAM_TASK_STACK_BYTES,
        links,                       // becomes arg
        TEMPOGRAM_TASK_PRIORITY,
        NULL,                        // we don't need a handle to it
        TEMPOGRAM_TASK_CORE);
    return ok == pdPASS ? ESP_OK : ESP_ERR_NO_MEM;
}
