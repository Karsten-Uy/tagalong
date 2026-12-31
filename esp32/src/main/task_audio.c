#include "app_config.h"
#include "audio_source.h"
#include "click.h"
#include "denoise.h"
#include "driver_audio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "fx_chain.h"
#include "fx_delay.h"
#include "fx_tremolo.h"
#include "output.h"
#include "tasks.h"
#include "tracker.h"
#include <math.h>
#include <string.h>

// Only this task uses these
static float block[AUDIO_BLOCK_SAMPLES];
static float click_block[AUDIO_BLOCK_SAMPLES];
static denoise_t *denoise;
static fx_delay_t *delay;
static fx_tremolo_t *tremolo;
static fx_chain_t *chain;
static click_t *click;
static output_t *output;

// Until the first ones arrive
static pedal_settings_t settings = {.beat.start_bpm = TEMPO_MIN_BPM, .output_gain = 1.0f};

/**
  Look for samples at the end of the input's range.

  @param samples      Straight from the input, before the gate and the effects
  @param num_samples  Number of samples
  @return true if any of them is louder than AUDIO_CLIPPED_LEVEL
 */
static bool has_clipped(const float *samples, int num_samples)
{
    // Samples go below 0 too, so compare how far each one is from 0
    for (int i = 0; i < num_samples; i++) {
        if (fabsf(samples[i]) > AUDIO_CLIPPED_LEVEL) {
            return true;
        }
    }
    return false;
}

/**
  Plays the audio through the effects, and passes a copy of each block to the novelty task.
  The effects follow the beat clock and the player's settings.

  @param arg  The task_links_t
 */
static void audio_task(void *arg)
{
    task_links_t *links = arg;
    uint32_t last_frame = 0;

    while (1) {
        // Get the next block of audio. If that fails, the block is silent
        if (audio_source_read(block, AUDIO_BLOCK_SAMPLES) != ESP_OK) {
            atomic_fetch_add(&links->failed_reads, 1);
        }

        // Count the blocks that were too loud for the input. This must come before anything changes
        // the block
        if (has_clipped(block, AUDIO_BLOCK_SAMPLES)) {
            atomic_fetch_add(&links->clipped_blocks, 1);
        }

        // Pass on a copy before the effects, so that the tracker hears the playing and not the
        // repeats, and also what is too soft for the noise gate. Only send whole blocks, or every
        // later one would be cut in the wrong place
        if (xStreamBufferSpacesAvailable(links->blocks) >= sizeof(block)) {
            xStreamBufferSend(links->blocks, block, sizeof(block), 0);
        } else {
            atomic_fetch_add(&links->dropped_blocks, 1);
        }

        // Follow the beat that the whole pedal uses: the held tempo, the tracked one or the
        // starting one. This loop is faster than the beat clock, so only use each frame once: an
        // old phase would pull the tremolo back
        beat_frame_t newest;
        if (xQueuePeek(links->beat, &newest, 0) == pdTRUE && newest.frame != last_frame) {
            last_frame = newest.frame;

            fx_delay_set_bpm(delay, newest.beat.bpm);
            fx_tremolo_set_bpm(tremolo, newest.beat.bpm);
            fx_tremolo_set_phase(tremolo, newest.beat.phase);

            // Only click for a tempo that is held or tracked, never at the starting one
            if (newest.beat.beat && (settings.beat.held || newest.beat.following)) {
                click_beat(click, newest.beat.phase, newest.beat.bpm);
            }
        }

        // Pass on what the player set. The effects fade to new values themselves, so this can be
        // done for every block. If there are no settings yet, both effects are off
        xQueuePeek(links->settings, &settings, 0);
        fx_delay_set_note(delay, settings.delay_note);
        fx_delay_set_mix(delay, settings.mix);
        fx_delay_set_feedback(delay, settings.feedback);
        fx_delay_set_enabled(delay, settings.delay_on);
        fx_tremolo_set_note(tremolo, settings.tremolo_note);
        fx_tremolo_set_depth(tremolo, settings.depth);
        fx_tremolo_set_enabled(tremolo, settings.tremolo_on);
        fx_chain_set_tremolo_first(chain, settings.tremolo_first);
        click_set_enabled(click, settings.click_on);
        click_set_level(click, settings.click_level);
        output_set_gain(output, settings.output_gain);
        output_set_mixed(output, settings.output_mixed);

        // Take the hiss out first, so that the delay does not repeat it
        denoise_process(denoise, block, block, AUDIO_BLOCK_SAMPLES);

        // Run both effects, in the order that the player chose
        fx_chain_process(chain, block, block, AUDIO_BLOCK_SAMPLES);

        // Make the click on its own, by adding it to silence, so that it can go to its own side
        memset(click_block, 0, sizeof(click_block));
        click_process(click, click_block, click_block, AUDIO_BLOCK_SAMPLES);

        // From here on, block is the left side and click_block the right side
        output_process(output, block, click_block, block, click_block, AUDIO_BLOCK_SAMPLES);

        // Waits for room in the output, which sets the pace of this loop
        if (driver_audio_write(block, click_block, AUDIO_BLOCK_SAMPLES) != ESP_OK) {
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
    // Create the objects that alter audio
    denoise_config_t denoise_config = {.sample_rate_hz = AUDIO_SAMPLE_RATE_HZ};
    denoise = denoise_create(&denoise_config);
    if (denoise == NULL)
        return ESP_ERR_INVALID_ARG;

    fx_delay_config_t delay_config = {.sample_rate_hz = AUDIO_SAMPLE_RATE_HZ,
                                      .tempo_min_bpm = TEMPO_MIN_BPM};
    delay = fx_delay_create(&delay_config);
    if (delay == NULL)
        return ESP_ERR_INVALID_ARG;

    fx_tremolo_config_t tremolo_config = {.sample_rate_hz = AUDIO_SAMPLE_RATE_HZ};
    tremolo = fx_tremolo_create(&tremolo_config);
    if (tremolo == NULL)
        return ESP_ERR_INVALID_ARG;

    fx_chain_config_t chain_config = {
        .sample_rate_hz = AUDIO_SAMPLE_RATE_HZ,
        .delay = delay,
        .tremolo = tremolo,
    };
    chain = fx_chain_create(&chain_config);
    if (chain == NULL)
        return ESP_ERR_INVALID_ARG;

    click_config_t click_config = {
        .sample_rate_hz = AUDIO_SAMPLE_RATE_HZ,
        .delay_sec = (float)STFT_HOP_SAMPLES / AUDIO_SAMPLE_RATE_HZ, // a beat can be a frame late
    };
    click = click_create(&click_config);
    if (click == NULL)
        return ESP_ERR_INVALID_ARG;

    output_config_t output_config = {.sample_rate_hz = AUDIO_SAMPLE_RATE_HZ};
    output = output_create(&output_config);
    if (output == NULL)
        return ESP_ERR_INVALID_ARG;

    // Create the task
    BaseType_t ok = xTaskCreatePinnedToCore(audio_task, "audio", AUDIO_TASK_STACK_BYTES, links,
                                            AUDIO_TASK_PRIORITY, NULL, AUDIO_TASK_CORE);
    return ok == pdPASS ? ESP_OK : ESP_ERR_NO_MEM;
}
