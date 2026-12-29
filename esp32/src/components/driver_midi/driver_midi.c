#include "driver_midi.h"
#include "esp_check.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "tinyusb.h"
#include "tinyusb_default_config.h"

static const char *TAG = "driver_midi";

// Each waiting message has a timer of its own, so that nothing has to be shared between
// the task that calls driver_midi_send and the one that runs the timers. There must be room
// for one frame: MIDI_CLOCK_MAX_TICKS, a Start and a Stop. They are gone one frame later
#define NUM_SLOTS 8

typedef struct {
    esp_timer_handle_t    timer;
    driver_midi_message_t message; // what to send when the timer runs out
} midi_slot_t;

static midi_slot_t slots[NUM_SLOTS];
static int         next_slot; // used in turn, so this is the one that has been free longest

// ---- What the computer reads when the board is plugged in -------------------

enum { ITF_MIDI, ITF_MIDI_STREAMING, ITF_COUNT }; // USB MIDI always takes two interfaces
#define ENDPOINT_MIDI 1

static const char *usb_strings[] = {
    (const char[]){0x09, 0x04}, // 0: the language, English
    "autoMD",                   // 1: manufacturer
    NULL,                       // 2: product; device_name, filled in by driver_midi_init
    "1",                        // 3: serial number
    NULL,                       // 4: MIDI port; device_name as well
};

#define USB_CONFIG_LENGTH (TUD_CONFIG_DESC_LEN + TUD_MIDI_DESC_LEN)
static const uint8_t usb_config[] = {
    // configuration number, interfaces, name, length, attributes, power in mA
    TUD_CONFIG_DESCRIPTOR(1, ITF_COUNT, 0, USB_CONFIG_LENGTH, 0, 100),
    // interface, name (in usb_strings), endpoint out, endpoint in, packet size
    TUD_MIDI_DESCRIPTOR(ITF_MIDI, 4, ENDPOINT_MIDI, 0x80 | ENDPOINT_MIDI, 64),
};

// ---- Helpers ----------------------------------------------------------------

/**
  Called by TinyUSB when the computer sends something. We don't use it, but it has to be
  read, or the computer waits until there is room.
 */
void tud_midi_rx_cb(uint8_t itf)
{
    (void)itf;
    uint8_t packet[4];
    while (tud_midi_available()) tud_midi_packet_read(packet);
}

/**
  Runs when a slot's timer runs out: send its message now. Runs in ESP-IDF's timer task,
  so it must be quick and never wait.

  @param arg  The midi_slot_t
 */
static void send_now(void *arg)
{
    const midi_slot_t *slot = arg;

    // Nobody to send to. A tick is useless later, so don't keep it
    if (!tud_midi_mounted()) return;

    const uint8_t byte = (uint8_t)slot->message;
    tud_midi_stream_write(0, &byte, 1);
}

// ---- Public functions -------------------------------------------------------

esp_err_t driver_midi_init(const driver_midi_config_t *config)
{
    ESP_RETURN_ON_FALSE(config->device_name != NULL, ESP_ERR_INVALID_ARG, TAG, "no device_name");

    // Only the pointer is stored: the name must stay valid, but config doesn't have to
    usb_strings[2] = config->device_name;
    usb_strings[4] = config->device_name;

    // One timer per slot. Each gets its own slot as arg, so send_now knows what to send
    for (int i = 0; i < NUM_SLOTS; i++) {
        const esp_timer_create_args_t timer_args = {
            .callback        = send_now,
            .arg             = &slots[i],
            .dispatch_method = ESP_TIMER_TASK,
            .name            = "midi",
        };
        ESP_RETURN_ON_ERROR(esp_timer_create(&timer_args, &slots[i].timer), TAG, "create timer failed");
    }

    // The USB part. Starts TinyUSB's own task, which talks to the computer
    tinyusb_config_t usb = TINYUSB_DEFAULT_CONFIG();
    usb.task.xCoreID                 = config->task_core;
    usb.task.priority                = config->task_priority;
    usb.descriptor.string            = usb_strings;
    usb.descriptor.string_count      = sizeof(usb_strings) / sizeof(usb_strings[0]);
    usb.descriptor.full_speed_config = usb_config;
    ESP_RETURN_ON_ERROR(tinyusb_driver_install(&usb), TAG, "USB setup failed");

    ESP_LOGI(TAG, "USB MIDI ready");
    return ESP_OK;
}

esp_err_t driver_midi_send(driver_midi_message_t message, float delay_sec)
{
    midi_slot_t *slot = &slots[next_slot];

    // If timer is still running, all slots are full
    if (esp_timer_is_active(slot->timer)) return ESP_ERR_INVALID_STATE;

    slot->message = message;

    // Start Timer
    uint64_t delay_us = (uint64_t)(delay_sec * 1e6f); 
    ESP_RETURN_ON_ERROR(esp_timer_start_once(slot->timer, delay_us), TAG, "start timer failed");

    // Increment slop
    next_slot = (next_slot + 1) % NUM_SLOTS;
    return ESP_OK;
}

bool driver_midi_is_connected(void)
{
    return tud_midi_mounted();
}
