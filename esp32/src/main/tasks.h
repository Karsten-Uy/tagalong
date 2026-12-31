#pragma once
#include "beat_clock.h"
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/stream_buffer.h"
#include "fx_note.h"
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>

/*
  The tasks, and what they pass to each other:

    audio ──blocks──> novelty ──frames──> tempogram
    (core 1)          + tracker <──measurements──
                         └──tempo, beat──> anyone who needs them

    controls ──settings──> anyone who needs them

  Each task owns its components, and nothing else touches them. Tasks only share
  copies, through the links below. No task ever waits to send: if there is no room,
  the data is dropped and counted.
*/

// One frame, from the novelty task to the tempogram task
typedef struct {
    float novelty;
    bool reset;     // true: forget what was played before this frame
    float hint_bpm; // the tempo to prefer; 0 = none
} novelty_frame_t;

// What the player wants, from the knobs, switches and buttons
typedef struct {
    float mix; // for the effects: see the setters in fx_delay.h and fx_tremolo.h
    float feedback;
    float depth;
    fx_note_t delay_note;
    fx_note_t tremolo_note;
    bool tremolo_first; // true: tremolo, then delay. false: delay, then tremolo
    bool delay_on;
    bool tremolo_on;
    bool click_on;
    float click_level; // loudest sample of the click, 0 to 1
    float output_gain; // for the guitar and the click; 1 = unchanged
    bool output_mixed; // true: the click is on the left too. false: only on the right
    int output_db;     // output_gain in decibels, for the display
    bool volume_sets_output; // Volume - and + change the output gain now

    beat_clock_settings_t beat; // held and starting tempo, and the taps
    float hint_bpm;             // the last tempo the player set; 0 = none yet
    uint32_t reset_count;       // one higher each time the player asks to listen again
} pedal_settings_t;

typedef struct {
    StreamBufferHandle_t blocks; // float samples, one block at a time
    QueueHandle_t frames;        // novelty_frame_t
    QueueHandle_t measurements;  // tracker_measurement_t, only the newest
    QueueHandle_t tempo;         // tracker_output_t, only the newest. Read it with
                                 // xQueuePeek, which leaves it there for the others
    QueueHandle_t beat;          // beat_frame_t, only the newest. Peek at it too
    QueueHandle_t settings;      // pedal_settings_t, only the newest. Peek at it too

    // Counts since start-up. All should stay 0
    atomic_uint dropped_blocks; // the novelty task fell behind
    atomic_uint dropped_frames; // the tempogram task fell behind
    atomic_uint failed_writes;  // the audio output stopped
    atomic_uint failed_reads;   // the audio input stopped
    atomic_uint clipped_blocks; // the guitar was too loud for the input
} task_links_t;

// The beat to use, from the novelty task
typedef struct {
    uint32_t frame; // one higher each time, to tell a new beat from one already read
    beat_clock_output_t beat;
} beat_frame_t;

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
esp_err_t task_controls_start(task_links_t *links); // needs driver_control_init first
esp_err_t task_display_start(task_links_t *links);  // needs driver_display_init first
esp_err_t task_audio_start(task_links_t *links);    // needs driver_audio_init first
