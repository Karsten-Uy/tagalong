#include "driver_control.h"
#include "driver/gpio.h"
#include "driver/ledc.h"
#include "dsp_math.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_check.h"

static const char *TAG = "driver_control";

#define ADC_UNIT        ADC_UNIT_2 // the audio input uses all of ADC1
#define ADC_READS       8  // averaged for each value, because a single one is noisy
#define SWITCH_IGNORE   3  // reads to ignore a switch for after it changes, while it bounces
#define BUTTON_READS    3  // equal reads in a row before a button counts

#define LED_FREQ_HZ     5000 // too fast to see as flicker
#define LED_BITS        10
#define LED_MAX_DUTY    (1 << LED_BITS) // always on

// Highest voltage of each small button, in the order of driver_control_button_t. Above the
// last one, nothing is pressed. About halfway between the voltages in docs/wiring.md
static const int BUTTON_MAX_MV[DRIVER_CONTROL_BUTTON_NONE] = {300, 820, 1350, 1960, 2680};

// One footswitch
typedef struct {
    bool down;        // the steady answer, without the bouncing
    int  ignore_left; // reads left in which it may still be bouncing
} footswitch_t;

// Footswitch
static int          pin_switch[DRIVER_CONTROL_SWITCH_COUNT];
static footswitch_t footswitch[DRIVER_CONTROL_SWITCH_COUNT];

// ADC Channels
static int                       pot_full_mv;
static adc_oneshot_unit_handle_t adc;
static adc_cali_handle_t         adc_to_mv;
static adc_channel_t             pot_channel[DRIVER_CONTROL_POT_COUNT];
static adc_channel_t             button_channel;

// Small buttons
static driver_control_button_t steady = DRIVER_CONTROL_BUTTON_NONE;
static driver_control_button_t last   = DRIVER_CONTROL_BUTTON_NONE;
static int                     count  = 0;


// ---- Setup ------------------------------------------------------------------

/**
  Prepare one pin for analog reading.

  @param pin      GPIO number
  @param channel  Filled with the ADC channel of that pin
  @return ESP_OK, or an error if the pin is not on ADC2
 */
static esp_err_t driver_control_init_analog_pin(int pin, adc_channel_t *channel)
{
    adc_unit_t unit;
    ESP_RETURN_ON_ERROR(adc_oneshot_io_to_channel(pin, &unit, channel), TAG, "GPIO %d is not analog", pin);
    ESP_RETURN_ON_FALSE(unit == ADC_UNIT, ESP_ERR_INVALID_ARG, TAG, "GPIO %d is not on ADC2", pin);

    const adc_oneshot_chan_cfg_t channel_cfg = {
        .atten    = ADC_ATTEN_DB_12, // the widest range, 0 to 3.1 V
        .bitwidth = ADC_BITWIDTH_DEFAULT,
    };
    return adc_oneshot_config_channel(adc, *channel, &channel_cfg);
}

/**
  Set up ADC2, its voltage correction, and the pins of the pots and small buttons.

  @param config  Settings; uses pin_pot and pin_buttons
  @return ESP_OK, or an error if a pin is not on ADC2 or the setup fails
 */
static esp_err_t driver_control_init_analog(const driver_control_config_t *config)
{
    const adc_oneshot_unit_init_cfg_t unit_cfg = {.unit_id = ADC_UNIT};
    ESP_RETURN_ON_ERROR(adc_oneshot_new_unit(&unit_cfg, &adc), TAG, "ADC setup failed");

    // Every chip measures a little differently. This uses the correction stored in ours
    const adc_cali_curve_fitting_config_t cali_cfg = {
        .unit_id  = ADC_UNIT,
        .atten    = ADC_ATTEN_DB_12,
        .bitwidth = ADC_BITWIDTH_DEFAULT,
    };
    ESP_RETURN_ON_ERROR(adc_cali_create_scheme_curve_fitting(&cali_cfg, &adc_to_mv), TAG,
                        "ADC calibration failed");

    for (int i = 0; i < DRIVER_CONTROL_POT_COUNT; i++) {
        ESP_RETURN_ON_ERROR(driver_control_init_analog_pin(config->pin_pot[i], &pot_channel[i]), TAG,
                            "pot %d failed", i);
    }
    return driver_control_init_analog_pin(config->pin_buttons, &button_channel);
}

/**
  Set up the footswitch pins as inputs with a pull-up, and remember them for
  driver_control_read_switch.

  @param config  Settings; uses pin_switch
  @return ESP_OK, or an error if a pin does not exist or the setup fails
 */
static esp_err_t driver_control_init_switches(const driver_control_config_t *config)
{
    for (int i = 0; i < DRIVER_CONTROL_SWITCH_COUNT; i++) {
        pin_switch[i] = config->pin_switch[i];
        ESP_RETURN_ON_FALSE(GPIO_IS_VALID_GPIO(pin_switch[i]), ESP_ERR_INVALID_ARG, TAG,
                            "there is no GPIO %d", pin_switch[i]);

        // The pull-up makes the pin read 1. A pressed switch connects it to GND: 0
        const gpio_config_t pin_cfg = {
            .pin_bit_mask = 1ULL << pin_switch[i],
            .mode         = GPIO_MODE_INPUT,
            .pull_up_en   = GPIO_PULLUP_ENABLE,
        };
        ESP_RETURN_ON_ERROR(gpio_config(&pin_cfg), TAG, "switch %d failed", i);
    }
    return ESP_OK;
}

/**
  Set up the LED pins for dimming, all off. Each pin switches on and off very fast, and the
  share of the time that it is on (its duty) is the brightness.

  @param config  Settings; uses pin_led
  @return ESP_OK, or an error if a pin cannot drive an LED or the setup fails
 */
static esp_err_t driver_control_init_leds(const driver_control_config_t *config)
{
    // One timer sets the speed for all the lights
    const ledc_timer_config_t timer_cfg = {
        .speed_mode      = LEDC_LOW_SPEED_MODE,
        .duty_resolution = LED_BITS,
        .timer_num       = LEDC_TIMER_0,
        .freq_hz         = LED_FREQ_HZ,
        .clk_cfg         = LEDC_AUTO_CLK,
    };
    ESP_RETURN_ON_ERROR(ledc_timer_config(&timer_cfg), TAG, "LED timer failed");

    // Each light has the channel with its own number
    for (int i = 0; i < DRIVER_CONTROL_LED_COUNT; i++) {
        const ledc_channel_config_t channel_cfg = {
            .gpio_num   = config->pin_led[i],
            .speed_mode = LEDC_LOW_SPEED_MODE,
            .channel    = (ledc_channel_t)i,
            .timer_sel  = LEDC_TIMER_0,
            .duty       = 0,
        };
        ESP_RETURN_ON_ERROR(ledc_channel_config(&channel_cfg), TAG, "LED %d failed", i);
    }
    return ESP_OK;
}

// ---- Footswitches -----------------------------------------------------------

/**
  Read one footswitch, without the bouncing. A press counts on the very first read that
  shows it, so that a tap is not late.

  @param sw   The switch, with its state from the last call
  @param pin  GPIO number
 */
static void driver_control_read_switch(footswitch_t *sw, int pin)
{
    // It changed a moment ago and may still be bouncing, so don't look at the pin yet
    if (sw->ignore_left > 0) {
        sw->ignore_left--;
        return;
    }

    // A pressed switch connects the pin to GND, so it reads 0
    bool pressed = gpio_get_level(pin) == 0;

    // Believe a change right away, then ignore the bounces that follow it
    if (pressed != sw->down) {
        sw->down = pressed;
        sw->ignore_left = SWITCH_IGNORE;
    }
}

// ---- Pots and small buttons -------------------------------------------------

/**
  Measure the voltage on an analog pin, averaged over ADC_READS.

  @param channel  The pin's ADC channel
  @param mv       Filled with the voltage in millivolts
  @return ESP_OK, or the error of the read that failed
 */
static esp_err_t driver_control_read_mv(adc_channel_t channel, int *mv)
{
    int sum = 0;
    int one_read = 0;

    for (int i = 0; i < ADC_READS; i++) {
        ESP_RETURN_ON_ERROR(adc_oneshot_get_calibrated_result(adc, adc_to_mv, channel, &one_read), TAG,
                    "ADC read failed");
        sum += one_read;
    }

    *mv = sum / ADC_READS;
    return ESP_OK;
}

/**
  How far a pot is turned. The pots are wired so that turning right lowers the voltage.

  @param mv  Its voltage
  @return 0 = fully left, 1 = fully right
 */
static float driver_control_pot_from_mv(int mv)
{
    return dsp_clamp(1.0f - mv / (float)pot_full_mv, 0.0f, 1.0f);
}

/**
  Which small button gives this voltage.

  @param mv  The voltage
  @return The button, or DRIVER_CONTROL_BUTTON_NONE
 */
static driver_control_button_t driver_control_button_from_mv(int mv)
{
    for (int i = 0; i < DRIVER_CONTROL_BUTTON_NONE; i++) {
        if (mv < BUTTON_MAX_MV[i]) {
            return (driver_control_button_t)i;
        }
    }
    return DRIVER_CONTROL_BUTTON_NONE;
}

/**
  The small button that is really pressed. While a button goes down or up, the voltage
  passes through those of other buttons, so a new one only counts after BUTTON_READS
  equal reads in a row.

  @param now  What driver_control_button_from_mv says at this read
  @return The button to believe
 */
static driver_control_button_t driver_control_steady_button(driver_control_button_t now)
{
    if (now == last) {
        count++;
    } else {
        count = 1;
    }

    last = now;
    if (count >= BUTTON_READS) {
        steady = now;
    }

    return steady;
}

// ---- Public functions -------------------------------------------------------

esp_err_t driver_control_init(const driver_control_config_t *config)
{
    ESP_RETURN_ON_FALSE(config->pot_full_mv > 0, ESP_ERR_INVALID_ARG, TAG, "bad pot_full_mv");
    pot_full_mv = config->pot_full_mv;

    ESP_RETURN_ON_ERROR(driver_control_init_switches(config), TAG, "switches failed");
    ESP_RETURN_ON_ERROR(driver_control_init_leds(config), TAG, "LEDs failed");
    ESP_RETURN_ON_ERROR(driver_control_init_analog(config), TAG, "analog inputs failed");
    return ESP_OK;
}

esp_err_t driver_control_read(driver_control_state_t *state)
{
    for (int i = 0; i < DRIVER_CONTROL_SWITCH_COUNT; i++) {
        driver_control_read_switch(&footswitch[i], pin_switch[i]);
        state->switch_down[i] = footswitch[i].down;
    }

    int mv;
    for (int i = 0; i < DRIVER_CONTROL_POT_COUNT; i++) {
        ESP_RETURN_ON_ERROR(driver_control_read_mv(pot_channel[i], &mv), TAG, "reading pot %d failed", i);
        state->pot[i] = driver_control_pot_from_mv(mv);
    }

    ESP_RETURN_ON_ERROR(driver_control_read_mv(button_channel, &mv), TAG, "reading the buttons failed");
    state->button = driver_control_steady_button(driver_control_button_from_mv(mv));
    return ESP_OK;
}

void driver_control_set_led(driver_control_led_t led, float brightness)
{
    float clamped_brightness = dsp_clamp(brightness, 0.0f, 1.0f);
    uint32_t duty = (uint32_t)(LED_MAX_DUTY * clamped_brightness);

    ledc_set_duty(LEDC_LOW_SPEED_MODE, (ledc_channel_t)led, duty);
    ledc_update_duty(LEDC_LOW_SPEED_MODE, (ledc_channel_t)led);
}
