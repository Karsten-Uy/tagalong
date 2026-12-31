/*

Shows every text of the pedal on the display, then counts. See README.md for what to expect.

*/

#include <stdio.h>
#include "app_config.h"
#include "driver_display.h"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define TEXT_MS     1500
#define COUNT_MS    100
#define COUNT_FROM  60
#define COUNT_TO    220

static const char *TAG = "display_test";

static const char *TEXTS[] = {
    "8888", "0123", "4567", "89", "1", "", "SPLt", "both", "G -4", "G  6", "t-d", "d-t", "CLIP",
};

/**
  Show a text and print how it went.

  @param text  What to show
 */
static void show(const char *text)
{
    int64_t   start_us = esp_timer_get_time();
    esp_err_t err = driver_display_show(text);
    int       took_us = (int)(esp_timer_get_time() - start_us);
    ESP_LOGI(TAG, "\"%s\": %s, %d us", text, esp_err_to_name(err), took_us);
}

void app_main(void)
{
    const driver_display_config_t config = {
        .pin_clk    = DISPLAY_PIN_CLK,
        .pin_dio    = DISPLAY_PIN_DIO,
        .brightness = DISPLAY_BRIGHTNESS,
    };
    // Carry on after an error, so that the wires can be checked while the test runs
    ESP_LOGI(TAG, "init: %s", esp_err_to_name(driver_display_init(&config)));

    while (1) {
        for (size_t i = 0; i < sizeof(TEXTS) / sizeof(TEXTS[0]); i++) {
            show(TEXTS[i]);
            vTaskDelay(pdMS_TO_TICKS(TEXT_MS));
        }

        ESP_LOGI(TAG, "the same text twice: the second must be quick");
        show("120");
        show("120");
        ESP_LOGI(TAG, "too long: %s", esp_err_to_name(driver_display_show("12345")));
        vTaskDelay(pdMS_TO_TICKS(TEXT_MS));

        ESP_LOGI(TAG, "counting from %d to %d", COUNT_FROM, COUNT_TO);
        for (int bpm = COUNT_FROM; bpm <= COUNT_TO; bpm++) {
            char text[12];
            snprintf(text, sizeof(text), "%d", bpm);
            driver_display_show(text);
            vTaskDelay(pdMS_TO_TICKS(COUNT_MS));
        }
    }
}
