#include "app_config.h"
#include "driver_midi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "midi_clock.h"
#include "novelty.h"
#include "tasks.h"
#include "tracker.h"
#include <math.h>

// A tracked tempo further than this from a new hint is wrong, as a fraction of the hint
#define HINT_TOL 0.1f

// Only this task uses these
static novelty_t *novelty;
static tracker_t *tracker;
static midi_clock_t *midi_clock;
static beat_clock_t *beat_clock;
static float block[AUDIO_BLOCK_SAMPLES];
static pedal_settings_t settings = {.beat.start_bpm = TEMPO_MIN_BPM}; // until the first one arrives

// The last requests this task acted on. A different value in the settings is a new request
static float hint_bpm;
static uint32_t reset_count;

static tracker_output_t tracker_out; // kept, so that the next frame can see the last beat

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
  Everything that happens once per frame: act on what the player asked for, move the beat
  along, send the MIDI clock, pass the frame on to the tempogram, and correct the beat if
  there is a new measurement.

  @param links  The links
  @param value  This frame's novelty value
 */
static void process_frame(task_links_t *links, float value)
{
    // Get the newest settings. If there are none yet, this keeps the ones we have
    xQueuePeek(links->settings, &settings, 0);

    // The player set a new tempo. Not while it is held, because every tap changes the hint: wait
    // until the pedal follows again, then act once on the last one
    if (!settings.beat.held && settings.hint_bpm != hint_bpm) {
        hint_bpm = settings.hint_bpm;

        // Let go of a beat that is far from the hint, such as one at half the tempo. A beat
        // close to it is right, so keep that one
        if (tracker_out.active && hint_bpm > 0.0f &&
            fabsf(tracker_out.bpm / hint_bpm - 1.0f) > HINT_TOL) {
            tracker_reset(tracker);
        }
    }

    // The player asked to listen again, so let go of the beat, whatever its tempo is
    bool listen_again = settings.reset_count != reset_count;
    if (listen_again) {
        reset_count = settings.reset_count;
        tracker_reset(tracker);
    }

    // Move the tracked beat along by one frame
    tracker_tick(tracker, value, &tracker_out);

    // Move the beat clock along too. It gives the beat to use: the tracked one, or its own while
    // the player holds a tempo or there is nothing to follow
    beat_clock_tracked_t tracked = {
        .active = tracker_out.active,
        .beat = tracker_out.beat,
        .phase = tracker_out.phase,
        .bpm = tracker_out.bpm,
    };
    beat_clock_output_t beat_clock_out;
    beat_clock_tick(beat_clock, &tracked, &settings.beat, &beat_clock_out);

    // The beat jumped instead of moving along by one frame, so move the MIDI clock with it
    if (beat_clock_out.jumped)
        midi_clock_relock(midi_clock, beat_clock_out.phase);

    // Send the MIDI clock while there is a tempo to trust: one that the player holds, or one
    // that is tracked. Not at the starting tempo, which nobody chose for this song
    midi_clock_beat_t cur_beat = {
        .active = settings.beat.held || beat_clock_out.following,
        .beat = beat_clock_out.beat,
        .phase = beat_clock_out.phase,
        .bpm = beat_clock_out.bpm,
    };
    midi_clock_output_t midi_clock_out;
    midi_clock_tick(midi_clock, &cur_beat, &midi_clock_out);

    send_midi(&midi_clock_out);

    // Send the new novelty frame to the tempogram task
    static uint32_t frames = 0;
    novelty_frame_t frame = {
        .novelty = value,
        .reset = listen_again ||
                 (frames % TEMPOGRAM_UPDATE_FRAMES == 0 && tracker_out.state == TRACKER_SILENT),
        .hint_bpm = hint_bpm,
    };
    frames++;
    if (xQueueSend(links->frames, &frame, 0) != pdTRUE) {
        atomic_fetch_add(&links->dropped_frames, 1);
    }

    // Correct the tracked beat, if the tempogram has finished a new measurement
    tracker_measurement_t meas;
    if (xQueueReceive(links->measurements, &meas, 0) == pdTRUE) {
        bool jumped = tracker_update(tracker, &meas, &tracker_out);

        // Pass the correction on to the beat clock, which does nothing with it while held
        tracked = (beat_clock_tracked_t){
            .active = tracker_out.active,
            .beat = tracker_out.beat,
            .phase = tracker_out.phase,
            .bpm = tracker_out.bpm,
        };
        beat_clock_correct(beat_clock, &tracked, jumped, &beat_clock_out);

        // Move the MIDI clock with a jump, but only if it follows the tracked beat. While the
        // player holds a tempo, the tracker can jump without changing the beat in use
        if (jumped && beat_clock_out.following) {
            midi_clock_relock(midi_clock, beat_clock_out.phase);
        }
    }

    // Share the newest beats with the other tasks: tempo is what the tracker heard, beat is the
    // one to use
    xQueueOverwrite(links->tempo, &tracker_out);
    beat_frame_t beat_frame = {.frame = frames, .beat = beat_clock_out};
    xQueueOverwrite(links->beat, &beat_frame);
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
    if (beat_clock == NULL)
        return ESP_ERR_INVALID_ARG;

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
