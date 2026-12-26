#include "app_config.h"
#include "audio_source.h"
#include "driver_audio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "fx_delay.h"
#include "fx_tremolo.h"
#include "tasks.h"
#include "tracker.h"

// Audio block
static float block[AUDIO_BLOCK_SAMPLES];

// FX Objects
static fx_delay_t   *delay;
static fx_tremolo_t *tremolo;

/**
  Plays the audio, and passes a copy of each block to the novelty task.

  @param arg  The task_links_t
 */
static void audio_task(void *arg)
{
    task_links_t *links = arg;
    float last_phase = -1.0f;

    while (1) {
        // Get the next block of audio
        audio_source_read(block, AUDIO_BLOCK_SAMPLES);

        // Only send whole blocks, or every later one would be cut in the wrong place
        if (xStreamBufferSpacesAvailable(links->blocks) >= sizeof(block)) {
            xStreamBufferSend(links->blocks, block, sizeof(block), 0);
        } else {
            atomic_fetch_add(&links->dropped_blocks, 1);
        }

        // See if there is a tempo reading
        tracker_output_t tempo;
        if (xQueuePeek(links->tempo, &tempo, 0) == pdTRUE) {
            if (tempo.active) {
                fx_delay_set_bpm(delay, tempo.bpm);
                fx_tremolo_set_bpm(tremolo, tempo.bpm);
                
                // The tracker is slower than this loop, so the same phase can come twice. Using an
                // old one again would pull the tremolo back so only pass in phase when its new
                if (tempo.phase != last_phase) {
                    fx_tremolo_set_phase(tremolo, tempo.phase);
                    last_phase = tempo.phase;
                }
            }
        }

        // Run the audio effects
        fx_delay_process(delay, block, block, AUDIO_BLOCK_SAMPLES);
        fx_tremolo_process(tremolo, block, block, AUDIO_BLOCK_SAMPLES);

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
    // Create FX objects
    fx_delay_config_t delay_config = {
        .sample_rate_hz = AUDIO_SAMPLE_RATE_HZ,
        .tempo_min_bpm  = TEMPO_MIN_BPM
    };
    delay = fx_delay_create(&delay_config);
    if (delay == NULL) return ESP_ERR_INVALID_ARG;

    fx_tremolo_config_t tremolo_config = {
        .sample_rate_hz = AUDIO_SAMPLE_RATE_HZ
    };
    tremolo = fx_tremolo_create(&tremolo_config);
    if (tremolo == NULL) return ESP_ERR_INVALID_ARG;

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
