#include "app_config.h"
#include "driver_midi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "midi_clock.h"
#include "novelty.h"
#include "tasks.h"
#include "tracker.h"

// Only this task uses these
static novelty_t *novelty;
static tracker_t *tracker;
static midi_clock_t *midi_clock;
static beat_clock_t *beat_clock;
static float block[AUDIO_BLOCK_SAMPLES];
static pedal_settings_t settings = {.beat.start_bpm = TEMPO_MIN_BPM}; // until the first one arrives

/**
  Send what the MIDI clock wants to send for this frame.

  @param midi  From midi_clock_tick
 */
static void send_midi(const midi_clock_output_t *midi)
{
    if (midi->stop)
        driver_midi_send(DRIVER_MIDI_STOP, 0.0f);
    if (midi->start)
        driver_midi_send(DRIVER_MIDI_START, 0.0f);
    for (int i = 0; i < midi->tick_count; i++) {
        driver_midi_send(DRIVER_MIDI_TICK, midi->delay_sec[i]);
    }
}

/**
  Everything that happens once per frame: move the beat along, pass the frame on to
  the tempogram, and correct the beat if there is a new measurement.

  @param links  The links
  @param value  This frame's novelty value
 */
static void process_frame(task_links_t *links, float value)
{
    xQueuePeek(links->settings, &settings, 0);

    // Advance the beat by 1 frame
    tracker_output_t out;
    tracker_tick(tracker, value, &out);

    // make the beat clock tick
    beat_clock_tracked_t tracked = {
        .active = out.active,
        .beat = out.beat,
        .phase = out.phase,
        .bpm = out.bpm,
    };
    beat_clock_output_t beat_clock_out;
    beat_clock_tick(beat_clock, &tracked, &settings.beat, &beat_clock_out);

    // Make the MIDI clock beat
    midi_clock_beat_t cur_beat = {
        .active = out.active,
        .beat = out.beat,
        .phase = out.phase,
        .bpm = out.bpm,
    };
    midi_clock_output_t midi_clock_out;
    midi_clock_tick(midi_clock, &cur_beat, &midi_clock_out);

    // Send the MIDI message
    send_midi(&midi_clock_out);

    // Send the new novelty frame to the tempogram task
    static uint32_t frames = 0;
    novelty_frame_t frame = {
        .novelty = value,
        .reset = frames % TEMPOGRAM_UPDATE_FRAMES == 0 && out.state == TRACKER_SILENT,
    };
    frames++;
    if (xQueueSend(links->frames, &frame, 0) != pdTRUE) {
        atomic_fetch_add(&links->dropped_frames, 1);
    }

    // Correct the beat, if the tempogram has finished a new measurement
    tracker_measurement_t meas;
    if (xQueueReceive(links->measurements, &meas, 0) == pdTRUE) {
        if (tracker_update(tracker, &meas, &out)) {
            midi_clock_relock(midi_clock, out.phase);
        }
    }

    // Share the newest beat with the other tasks
    xQueueOverwrite(links->tempo, &out);
}

/**
  Turns blocks of audio into novelty, and calls process_frame for each value.

  @param arg  The task_links_t
 */
static void novelty_task(void *arg)
{
    task_links_t *links = arg;

    while (1) {

        // Sleep until there is a whole block
        size_t received = xStreamBufferReceive(links->blocks, block, sizeof(block), portMAX_DELAY);
        if (received != sizeof(block))
            continue;

        // Determine novelty with the currently received data
        float value;
        bool have_new_value = novelty_process(novelty, block, AUDIO_BLOCK_SAMPLES, &value);

        // If there is a new value, process the frame
        if (have_new_value) {
            process_frame(links, value);
        }
    }
}

esp_err_t task_novelty_start(task_links_t *links)
{
    // Create novelty object
    novelty_config_t novelty_config = {
        .hop_samples = STFT_HOP_SAMPLES,
    };
    novelty = novelty_create(&novelty_config);
    if (novelty == NULL)
        return ESP_ERR_INVALID_ARG;

    // Create MIDI clock object
    midi_clock_config_t midi_clock_config = {
        .frame_sec = (float)STFT_HOP_SAMPLES / AUDIO_SAMPLE_RATE_HZ,
    };
    midi_clock = midi_clock_create(&midi_clock_config);
    if (midi_clock == NULL)
        return ESP_ERR_INVALID_ARG;

    // Create the beat clock
    beat_clock_config_t beat_clock_config = {
        .frame_sec = (float)STFT_HOP_SAMPLES / AUDIO_SAMPLE_RATE_HZ,
    };
    beat_clock = beat_clock_create(&beat_clock_config);

    // Create tracker object
    tracker_config_t tracker_config = {
        .frame_sec = (float)STFT_HOP_SAMPLES / AUDIO_SAMPLE_RATE_HZ,
        .update_frames = TEMPOGRAM_UPDATE_FRAMES,
        .tempo_min_bpm = TEMPO_MIN_BPM,
        .tempo_max_bpm = TEMPO_MAX_BPM,
        .on_level = TRACKER_ON_LEVEL,
    };
    tracker = tracker_create(&tracker_config);
    if (tracker == NULL)
        return ESP_ERR_INVALID_ARG;

    // Create the task
    BaseType_t ok = xTaskCreatePinnedToCore(novelty_task, "novelty", NOVELTY_TASK_STACK_BYTES,
                                            links, NOVELTY_TASK_PRIORITY, NULL, NOVELTY_TASK_CORE);
    return ok == pdPASS ? ESP_OK : ESP_ERR_NO_MEM;
}
