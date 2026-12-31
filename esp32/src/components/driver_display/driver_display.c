#include "driver_display.h"
#include "driver/gpio.h"
#include "esp_check.h"
#include "esp_rom_sys.h"
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

static const char *TAG = "driver_display";

// Half of one clock pulse. Slow, because some modules have capacitors on both wires
#define HALF_CLOCK_US 100

// The first byte of a message says what the message is
#define CMD_WRITE 0x40       // digits will follow, from left to right
#define CMD_FIRST_DIGIT 0xC0 // start at the left digit; its segments come after this byte
#define CMD_ON 0x88          // turn on; add the brightness to it

// One bit for each segment of a digit:
//
//      AAA
//     F   B
//     F   B
//      GGG
//     E   C
//     E   C
//      DDD
//
#define SEG_A (1 << 0)
#define SEG_B (1 << 1)
#define SEG_C (1 << 2)
#define SEG_D (1 << 3)
#define SEG_E (1 << 4)
#define SEG_F (1 << 5)
#define SEG_G (1 << 6)

// The segments of each character. One that is not listed is 0, so it is blank
static const uint8_t SEGMENTS[128] = {
    ['0'] = SEG_A | SEG_B | SEG_C | SEG_D | SEG_E | SEG_F,
    ['1'] = SEG_B | SEG_C,
    ['2'] = SEG_A | SEG_B | SEG_D | SEG_E | SEG_G,
    ['3'] = SEG_A | SEG_B | SEG_C | SEG_D | SEG_G,
    ['4'] = SEG_B | SEG_C | SEG_F | SEG_G,
    ['5'] = SEG_A | SEG_C | SEG_D | SEG_F | SEG_G,
    ['6'] = SEG_A | SEG_C | SEG_D | SEG_E | SEG_F | SEG_G,
    ['7'] = SEG_A | SEG_B | SEG_C,
    ['8'] = SEG_A | SEG_B | SEG_C | SEG_D | SEG_E | SEG_F | SEG_G,
    ['9'] = SEG_A | SEG_B | SEG_C | SEG_D | SEG_F | SEG_G,
    ['-'] = SEG_G,

    ['S'] = SEG_A | SEG_C | SEG_D | SEG_F | SEG_G,
    ['P'] = SEG_A | SEG_B | SEG_E | SEG_F | SEG_G,
    ['L'] = SEG_D | SEG_E | SEG_F,
    ['t'] = SEG_D | SEG_E | SEG_F | SEG_G,
    ['b'] = SEG_C | SEG_D | SEG_E | SEG_F | SEG_G,
    ['o'] = SEG_C | SEG_D | SEG_E | SEG_G,
    ['h'] = SEG_C | SEG_E | SEG_F | SEG_G,
    ['G'] = SEG_A | SEG_C | SEG_D | SEG_E | SEG_F,
    ['d'] = SEG_B | SEG_C | SEG_D | SEG_E | SEG_G,
    ['C'] = SEG_A | SEG_D | SEG_E | SEG_F,
    ['I'] = SEG_B | SEG_C,
};

static int pin_clk;
static int pin_dio;
static int display_brightness;

static uint8_t prev_digits[DRIVER_DISPLAY_DIGITS]; // segments, from left to right
static bool prev_known;                            // true if the display shows prev_digits

// ---- The two wires ----------------------------------------------------------
// Both wires are "open drain": 0 pulls the wire to GND, 1 lets go of it and a resistor pulls
// it up. That is why the display can pull DIO low to answer, without a short circuit

/**
  Set the clock wire, then wait HALF_CLOCK_US.

  @param level  0 or 1
 */
static void driver_display_set_clk(int level)
{
    gpio_set_level(pin_clk, level);
    esp_rom_delay_us(HALF_CLOCK_US);
}

/**
  Set the data wire, then wait HALF_CLOCK_US.

  @param level  0 or 1; 1 also lets the display use the wire
 */
static void driver_display_set_dio(int level)
{
    gpio_set_level(pin_dio, level);
    esp_rom_delay_us(HALF_CLOCK_US);
}

// ---- Messages ---------------------------------------------------------------
// The rule: DIO only changes while CLK is 0. Breaking it on purpose marks the start and end:
//
//           start    bit 0   bit 1  ...  bit 7   answer    stop
//     CLK  ‾‾‾‾‾\____/‾‾\____/‾‾\__ ... __/‾‾\____/‾‾\_____/‾‾‾‾‾
//     DIO  ‾‾\_____<  b0  ><  b1  > ... <  b7  >< display >__/‾‾
//
// Between start and stop, CLK is 0 whenever a function returns

/**
  Start a message: DIO falls while CLK is 1. Both wires are 1 before it and 0 after it.
 */
static void driver_display_start(void)
{
    driver_display_set_dio(0);
    driver_display_set_clk(0);
}

/**
  End a message: DIO rises while CLK is 1. CLK is 0 before it, and both wires are 1 after it.
 */
static void driver_display_stop(void)
{
    // DIO may be 1 now. Lower it while CLK is still 0, so that it can rise after CLK does
    driver_display_set_dio(0);
    driver_display_set_clk(1);
    driver_display_set_dio(1);
}

/**
  Send one byte, lowest bit first, and read the display's answer. CLK is 0 before and after.

  @param byte  What to send
  @return true if the display answered
 */
static bool driver_display_write_byte(uint8_t byte)
{
    // The display reads DIO when CLK rises, so DIO is set before that
    for (int i = 0; i < 8; i++) {
        driver_display_set_dio(byte >> i & 1U);
        driver_display_set_clk(1);
        driver_display_set_clk(0);
    }

    // Let go of DIO for one more clock pulse. The display pulls it low if it heard the byte
    driver_display_set_dio(1);
    driver_display_set_clk(1);
    int read = gpio_get_level(pin_dio);
    driver_display_set_clk(0);

    return read == 0;
}

/**
  Send one whole message, from start to stop. Gives up at the first byte without an answer.

  @param bytes      What to send
  @param num_bytes  How many
  @return ESP_OK, or ESP_ERR_NOT_FOUND if the display did not answer every byte
 */
static esp_err_t driver_display_send(const uint8_t *bytes, size_t num_bytes)
{
    esp_err_t err = ESP_OK;

    driver_display_start();
    for (size_t i = 0; i < num_bytes; i++) {
        if (!driver_display_write_byte(bytes[i])) {
            err = ESP_ERR_NOT_FOUND;
            break;
        }
    }

    // Also after an error, or the wires are not back at 1 for the next message
    driver_display_stop();
    return err;
}

// ---- Public functions -------------------------------------------------------

esp_err_t driver_display_init(const driver_display_config_t *config)
{
    ESP_RETURN_ON_FALSE(GPIO_IS_VALID_OUTPUT_GPIO(config->pin_clk), ESP_ERR_INVALID_ARG, TAG,
                        "bad pin_clk");
    ESP_RETURN_ON_FALSE(GPIO_IS_VALID_OUTPUT_GPIO(config->pin_dio), ESP_ERR_INVALID_ARG, TAG,
                        "bad pin_dio");
    ESP_RETURN_ON_FALSE(config->brightness >= 0 &&
                            config->brightness <= DRIVER_DISPLAY_BRIGHTNESS_MAX,
                        ESP_ERR_INVALID_ARG, TAG, "bad brightness");
    pin_clk = config->pin_clk;
    pin_dio = config->pin_dio;
    display_brightness = config->brightness;

    // Both wires rest at 1. Set that first, or they would drop to 0 for a moment
    gpio_set_level(pin_clk, 1);
    gpio_set_level(pin_dio, 1);
    const gpio_config_t pin_cfg = {
        .pin_bit_mask = (1ULL << pin_clk) | (1ULL << pin_dio),
        .mode = GPIO_MODE_INPUT_OUTPUT_OD, // open drain, and still readable
        .pull_up_en = GPIO_PULLUP_ENABLE,
    };
    ESP_RETURN_ON_ERROR(gpio_config(&pin_cfg), TAG, "pins failed");
    esp_rom_delay_us(HALF_CLOCK_US);

    // The display keeps its old text when only the ESP32 restarts
    return driver_display_show("");
}

esp_err_t driver_display_show(const char *text)
{
    size_t length = strlen(text);
    if (length > DRIVER_DISPLAY_DIGITS) {
        return ESP_ERR_INVALID_ARG;
    }

    // A short text goes to the right. The digits before it stay 0, which is blank
    uint8_t digits[DRIVER_DISPLAY_DIGITS] = {};
    for (size_t i = 0; i < length; i++) {
        unsigned char c = (unsigned char)text[i];
        if (c < sizeof(SEGMENTS)) {
            digits[DRIVER_DISPLAY_DIGITS - length + i] = SEGMENTS[c];
        }
    }

    // Sending is slow, so skip it if the display already shows this
    if (prev_known && memcmp(prev_digits, digits, DRIVER_DISPLAY_DIGITS) == 0) {
        return ESP_OK;
    }
    // If a send fails, nobody knows what the display shows, so the next call must send again
    prev_known = false;

    const uint8_t write[] = {CMD_WRITE};
    const uint8_t message[] = {CMD_FIRST_DIGIT, digits[0], digits[1], digits[2], digits[3]};
    const uint8_t on[] = {CMD_ON + display_brightness};
    ESP_RETURN_ON_ERROR(driver_display_send(write, sizeof(write)), TAG, "no answer");
    ESP_RETURN_ON_ERROR(driver_display_send(message, sizeof(message)), TAG, "no answer");
    ESP_RETURN_ON_ERROR(driver_display_send(on, sizeof(on)), TAG, "no answer");

    memcpy(prev_digits, digits, DRIVER_DISPLAY_DIGITS);
    prev_known = true;
    return ESP_OK;
}
