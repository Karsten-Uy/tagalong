/*

Prints every knob and press, and lights every LED. See README.md for what to expect.

*/

#include <math.h>
#include "app_config.h"
#include "driver_controls.h"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

// What is wired so far. An analog pin with nothing on it picks up noise, and would print all
// the time. The footswitches and LEDs need no setting
#define WIRED_POTS      0 // 0 to 4, in the order Mix, Repeats, Depth, Note
#define WIRED_BUTTONS   0 // 1 once the small buttons and their 10 k resistor are there

#define READ_MS         10
#define LED_STEP_MS     500
#define POT_CHANGE      0.02f // print the pots after one of them moved this much
#define POT_PRINT_US    200000   // but not more often than this
#define REPORT_US       10000000 // how often to print the longest read

static const char *TAG = "controls_test";

static const char *POTS[]     = {"Mix", "Repeats", "Depth", "Note"};
static const char *SWITCHES[] = {"Delay", "Tremolo", "Tap / Hold", "Click"};
static const char *BUTTONS[]  = {"Level", "Volume -", "Volume +", "BPM -", "BPM +", "none"};
static const char *LEDS[]     = {"Delay", "Tremolo", "Beat", "Locked", "Hold", "Slower", "Faster"};

// The LED that shows each footswitch. The Beat LED shows how far Mix is turned
static const driver_controls_led_t SWITCH_LED[DRIVER_CONTROLS_SWITCH_COUNT] = {
    DRIVER_CONTROLS_LED_DELAY,
    DRIVER_CONTROLS_LED_TREMOLO,
    DRIVER_CONTROLS_LED_HOLD,
    DRIVER_CONTROLS_LED_LOCKED,
};

static void light_each_led(void)
{
    for (int i = 0; i < DRIVER_CONTROLS_LED_COUNT; i++) {
        ESP_LOGI(TAG, "LED %s", LEDS[i]);
        driver_controls_set_led((driver_controls_led_t)i, 1.0f);
        vTaskDelay(pdMS_TO_TICKS(LED_STEP_MS));
        driver_controls_set_led((driver_controls_led_t)i, 0.0f);
    }
}

static void check_switches(const driver_controls_state_t *state)
{
    static bool was_down[DRIVER_CONTROLS_SWITCH_COUNT];
    static int  presses[DRIVER_CONTROLS_SWITCH_COUNT];

    for (int i = 0; i < DRIVER_CONTROLS_SWITCH_COUNT; i++) {
        if (state->switch_down[i] == was_down[i]) continue;
        was_down[i] = state->switch_down[i];
        driver_controls_set_led(SWITCH_LED[i], was_down[i] ? 1.0f : 0.0f);
        if (was_down[i]) {
            ESP_LOGI(TAG, "%s down, press %d", SWITCHES[i], ++presses[i]);
        } else {
            ESP_LOGI(TAG, "%s up", SWITCHES[i]);
        }
    }
}

static void check_buttons(const driver_controls_state_t *state)
{
    static driver_controls_button_t last = DRIVER_CONTROLS_BUTTON_NONE;
    if (!WIRED_BUTTONS || state->button == last) return;
    last = state->button;
    ESP_LOGI(TAG, "button: %s", BUTTONS[last]);
}

static void check_pots(const driver_controls_state_t *state)
{
    static float   shown[DRIVER_CONTROLS_POT_COUNT] = {-1.0f, -1.0f, -1.0f, -1.0f};
    static int64_t shown_us;

    bool moved = false;
    for (int i = 0; i < WIRED_POTS; i++) {
        if (fabsf(state->pot[i] - shown[i]) >= POT_CHANGE) moved = true;
    }
    if (!moved || esp_timer_get_time() - shown_us < POT_PRINT_US) return;

    shown_us = esp_timer_get_time();
    for (int i = 0; i < WIRED_POTS; i++) {
        shown[i] = state->pot[i];
        ESP_LOGI(TAG, "%-8s %.2f", POTS[i], (double)shown[i]);
    }
}

void app_main(void)
{
    const driver_controls_config_t config = {
        .pin_pot     = {CONTROLS_PIN_MIX, CONTROLS_PIN_REPEATS, CONTROLS_PIN_DEPTH, CONTROLS_PIN_NOTE},
        .pin_switch  = {CONTROLS_PIN_SW_DELAY, CONTROLS_PIN_SW_TREMOLO, CONTROLS_PIN_SW_TAP,
                        CONTROLS_PIN_SW_CLICK},
        .pin_buttons = CONTROLS_PIN_BUTTONS,
        .pin_led     = {CONTROLS_PIN_LED_DELAY, CONTROLS_PIN_LED_TREMOLO, CONTROLS_PIN_LED_BEAT,
                        CONTROLS_PIN_LED_LOCKED, CONTROLS_PIN_LED_HOLD, CONTROLS_PIN_LED_SLOWER,
                        CONTROLS_PIN_LED_FASTER},
        .pot_full_mv = CONTROLS_POT_FULL_MV,
    };
    ESP_ERROR_CHECK(driver_controls_init(&config));
    light_each_led();
    ESP_LOGI(TAG, "ready: press and turn everything");

    int64_t    longest_us = 0, reported_us = esp_timer_get_time();
    TickType_t woke = xTaskGetTickCount();
    while (1) {
        driver_controls_state_t state;
        int64_t start_us = esp_timer_get_time();
        ESP_ERROR_CHECK(driver_controls_read(&state));
        int64_t now_us = esp_timer_get_time();
        if (now_us - start_us > longest_us) longest_us = now_us - start_us;

        check_switches(&state);
        check_buttons(&state);
        check_pots(&state);
        if (WIRED_POTS > 0) driver_controls_set_led(DRIVER_CONTROLS_LED_BEAT, state.pot[DRIVER_CONTROLS_POT_MIX]);

        if (now_us - reported_us >= REPORT_US) {
            ESP_LOGI(TAG, "longest read: %d us", (int)longest_us);
            reported_us = now_us;
        }
        xTaskDelayUntil(&woke, pdMS_TO_TICKS(READ_MS));
    }
}
