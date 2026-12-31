/*

Main orchestrator file, should only be for connecting apps and setup, no
real logic should be here

*/

#include "app_config.h"
#include "audio_source.h"
#include "driver_audio.h"
#include "driver_control.h"
#include "driver_display.h"
#include "driver_midi.h"
#include "esp_err.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "tasks.h"
#include "tracker.h"

static const char *TAG = "main";

// What the tasks pass to each other. Static, so it is not on app_main's stack: the tasks keep
// a pointer to it, so it must exist for as long as they run, even if app_main returns
static task_links_t links;

void app_main(void) {

    // ---------------------------------------------
    // General Initialization
    driver_audio_config_t driver_audio_cfg = {
        .sample_rate_hz = AUDIO_SAMPLE_RATE_HZ,
        .block_samples  = AUDIO_BLOCK_SAMPLES,
        .dma_blocks     = AUDIO_DMA_BLOCKS,
        .auto_clear     = AUDIO_AUTO_CLEAR,
        .write_timeout_ms = AUDIO_WRITE_TIMEOUT_MS,
        .pin_bclk       = AUDIO_PIN_BCLK,
        .pin_lrck       = AUDIO_PIN_LRCK,
        .pin_dout       = AUDIO_PIN_DOUT,
    };
    ESP_ERROR_CHECK(driver_audio_init(&driver_audio_cfg));

    // After the output, because the search for a quiet start needs its clocks to be running
    ESP_ERROR_CHECK(audio_source_init());

    driver_midi_config_t driver_midi_cfg = {
        .device_name   = MIDI_DEVICE_NAME,
        .task_core     = MIDI_USB_TASK_CORE,
        .task_priority = MIDI_USB_TASK_PRIORITY,
    };
    ESP_ERROR_CHECK(driver_midi_init(&driver_midi_cfg));

    driver_control_config_t driver_control_cfg = {
        .pin_pot     = {CONTROLS_PIN_MIX, CONTROLS_PIN_FEEDBACK, CONTROLS_PIN_DEPTH, CONTROLS_PIN_NOTE},
        .pin_switch  = {CONTROLS_PIN_SW_DELAY, CONTROLS_PIN_SW_TREMOLO, CONTROLS_PIN_SW_TAP,
                        CONTROLS_PIN_SW_CLICK},
        .pin_buttons = CONTROLS_PIN_BUTTONS,
        .pin_led     = {CONTROLS_PIN_LED_DELAY, CONTROLS_PIN_LED_TREMOLO, CONTROLS_PIN_LED_CLICK,
                        CONTROLS_PIN_LED_BEAT, CONTROLS_PIN_LED_HOLD, CONTROLS_PIN_LED_SLOWER,
                        CONTROLS_PIN_LED_FASTER},
        .pot_full_mv = CONTROLS_POT_FULL_MV,
    };
    ESP_ERROR_CHECK(driver_control_init(&driver_control_cfg));

    driver_display_config_t driver_display_cfg = {
        .pin_clk    = DISPLAY_PIN_CLK,
        .pin_dio    = DISPLAY_PIN_DIO,
        .brightness = DISPLAY_BRIGHTNESS,
    };
    // Not ESP_ERROR_CHECK: a loose display wire must not stop the sound
    if (driver_display_init(&driver_display_cfg) != ESP_OK) {
        ESP_LOGW(TAG, "the display does not answer");
    }


    // ---------------------------------------------
    // Create tasks and verify that they are created fine
    ESP_ERROR_CHECK(tasks_create_links(&links));
    ESP_ERROR_CHECK(task_tempogram_start(&links));
    ESP_ERROR_CHECK(task_novelty_start(&links));
    ESP_ERROR_CHECK(task_controls_start(&links));
    ESP_ERROR_CHECK(task_display_start(&links));
    ESP_ERROR_CHECK(task_audio_start(&links));

    // once a second log the current tempo
    while (1) {
        vTaskDelay(pdMS_TO_TICKS(1000));

        tracker_output_t tempo;
        if (xQueuePeek(links.tempo, &tempo, 0) == pdTRUE) {
            ESP_LOGI(TAG, "state %d, active %d, %.2f bpm", tempo.state, tempo.active, (double)tempo.bpm);
        } else {
            ESP_LOGW(TAG, "no tempo yet");
        }

        ESP_LOGI(TAG, "dropped blocks %u, dropped frames %u, failed writes %u, failed reads %u",
                atomic_load(&links.dropped_blocks),
                atomic_load(&links.dropped_frames),
                atomic_load(&links.failed_writes),
                atomic_load(&links.failed_reads));
    }
}
