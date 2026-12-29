#include "app_config.h"
#include "audio_source.h"
#include "driver_audio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "fx_delay.h"
#include "fx_tremolo.h"
#include "tasks.h"
#include "tracker.h"

// Only this task uses these
static float block[AUDIO_BLOCK_SAMPLES];
static fx_delay_t *delay;
static fx_tremolo_t *tremolo;
static pedal_settings_t settings = {.beat.start_bpm = TEMPO_MIN_BPM}; // until the first one arrives

/**
  Plays the audio through the effects, and passes a copy of each block to the novelty task.
  The effects follow the beat clock and the player's settings.

  @param arg  The task_links_t
 */
static void audio_task(void *arg)
{
    task_links_t *links = arg;
    float last_phase = -1.0f; // the last phase the tremolo got; -1 = none yet

    while (1) {
        // Get the next block of audio
        audio_source_read(block, AUDIO_BLOCK_SAMPLES);

        // Pass on a copy before the effects, so that the tracker hears the playing and not the
        // repeats. Only send whole blocks, or every later one would be cut in the wrong place
        if (xStreamBufferSpacesAvailable(links->blocks) >= sizeof(block)) {
            xStreamBufferSend(links->blocks, block, sizeof(block), 0);
        } else {
            atomic_fetch_add(&links->dropped_blocks, 1);
        }

        // Follow the beat that the whole pedal uses: the held tempo, the tracked one or the
        // starting one. The delay only needs the bpm, because a repeat is a time after the note
        beat_clock_output_t beat;
        if (xQueuePeek(links->beat, &beat, 0) == pdTRUE) {
            fx_delay_set_bpm(delay, beat.bpm);
            fx_tremolo_set_bpm(tremolo, beat.bpm);

            // This loop is faster than the beat clock, so the same phase can come twice. Using an
            // old one again would pull the tremolo back, so only pass it on when it's new
            if (beat.phase != last_phase) {
                fx_tremolo_set_phase(tremolo, beat.phase);
                last_phase = beat.phase;
            }
        }

        // Pass on what the player set. The effects fade to new values themselves, so this can be
        // done for every block. If there are no settings yet, both effects are off
        xQueuePeek(links->settings, &settings, 0);
        fx_delay_set_note(delay, settings.note);
        fx_delay_set_mix(delay, settings.mix);
        fx_delay_set_feedback(delay, settings.feedback);
        fx_delay_set_enabled(delay, settings.delay_on);
        fx_tremolo_set_note(tremolo, settings.note);
        fx_tremolo_set_depth(tremolo, settings.depth);
        fx_tremolo_set_enabled(tremolo, settings.tremolo_on);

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
    // Create the effects
    fx_delay_config_t delay_config = {.sample_rate_hz = AUDIO_SAMPLE_RATE_HZ,
                                      .tempo_min_bpm = TEMPO_MIN_BPM};
    delay = fx_delay_create(&delay_config);
    if (delay == NULL)
        return ESP_ERR_INVALID_ARG;

    fx_tremolo_config_t tremolo_config = {.sample_rate_hz = AUDIO_SAMPLE_RATE_HZ};
    tremolo = fx_tremolo_create(&tremolo_config);
    if (tremolo == NULL)
        return ESP_ERR_INVALID_ARG;

    // Create the task
    BaseType_t ok = xTaskCreatePinnedToCore(audio_task, "audio", AUDIO_TASK_STACK_BYTES, links,
                                            AUDIO_TASK_PRIORITY, NULL, AUDIO_TASK_CORE);
    return ok == pdPASS ? ESP_OK : ESP_ERR_NO_MEM;
}
