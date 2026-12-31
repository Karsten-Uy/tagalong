#pragma once
#include <assert.h> // static_assert, in C and in C++

/*
  Settings for this device: pins, rates and task setup.

  Only files in main/, pedal_sim and the plugin include this. Pass values to
  components through their config structs. Values that several components share
  (STFT hop, tempo range, ...) go here too. Constants that only one component
  uses belong in it.
*/

// ---- driver_audio -----------------------------------------------------------
// Exactly half of the rate at which the ESP32's own ADC measures. The DAC's clocks leak into that
// ADC, and only at this rate the leak is a steady voltage and not a hum
#ifndef AUDIO_SAMPLE_RATE_HZ // model_tests uses the notebook's rate
#define AUDIO_SAMPLE_RATE_HZ 41667
#endif
#define AUDIO_BLOCK_SAMPLES 128    // 3.1 ms per block
#define AUDIO_DMA_BLOCKS 3         // blocks queued each way; fewer = less delay
#define AUDIO_AUTO_CLEAR true      // play silence when late, not old audio
#define AUDIO_WRITE_TIMEOUT_MS 100 // longer wait than this means output has stopped
#define AUDIO_READ_TIMEOUT_MS 100  // the same for the input
#define AUDIO_LIVE_INPUT 1         // 1: play the guitar; 0: the clip in flash

// A louder input sample is at the end of the ADC's range. Below 1, because the input does not rest
// exactly in the middle of that range
#define AUDIO_CLIPPED_LEVEL 0.9f

#define AUDIO_PIN_BCLK 15
#define AUDIO_PIN_LRCK 16
#define AUDIO_PIN_DOUT 17
#define AUDIO_PIN_GUITAR 1 // analog, and must be on ADC1: GPIO 1 to 10

// ---- Tempo (shared by the novelty, tempogram and tracker) -------------------
#define STFT_HOP_SAMPLES 256       // one frame, 6.1 ms
#define TEMPOGRAM_UPDATE_FRAMES 64 // frames between measurements, 393 ms
#define TEMPO_MIN_BPM 60.0f
#define TEMPO_MAX_BPM 220.0f
#define TRACKER_ON_LEVEL 20.0f // notebook value; retune with the real input

// ---- driver_control --------------------------------------------------------
// The pots and the small buttons must be on ADC2, GPIO 11 to 20: the guitar needs all of ADC1
#define CONTROLS_PIN_MIX 11
#define CONTROLS_PIN_FEEDBACK 12
#define CONTROLS_PIN_DEPTH 13
#define CONTROLS_PIN_NOTE 14
#define CONTROLS_PIN_BUTTONS 18 // all five small buttons

#define CONTROLS_PIN_SW_DELAY 10
#define CONTROLS_PIN_SW_TREMOLO 4
#define CONTROLS_PIN_SW_TAP 5
#define CONTROLS_PIN_SW_CLICK 6

#define CONTROLS_PIN_LED_DELAY 42
#define CONTROLS_PIN_LED_TREMOLO 41
#define CONTROLS_PIN_LED_CLICK 40
#define CONTROLS_PIN_LED_BEAT 39
#define CONTROLS_PIN_LED_HOLD 38
#define CONTROLS_PIN_LED_SLOWER 47
#define CONTROLS_PIN_LED_FASTER 2

#define CONTROLS_POT_FULL_MV 3050 // a pot turned fully left; measure yours
#define CONTROLS_READ_MS 10       // how often to read them; driver_control expects 10

// ---- driver_display ---------------------------------------------------------
#define DISPLAY_PIN_CLK 9
#define DISPLAY_PIN_DIO 7
#define DISPLAY_BRIGHTNESS 2 // 0 to 7
#define DISPLAY_UPDATE_MS 50   // how often to look for a new text
#define DISPLAY_RETRY_MS 1000  // extra wait when the display does not answer

// ---- driver_midi ------------------------------------------------------------
#define MIDI_DEVICE_NAME "autoMD"
#define MIDI_USB_TASK_CORE 0      // away from the audio
#define MIDI_USB_TASK_PRIORITY 15 // above the novelty and tempogram, or ticks wait for them

// ---- Tasks (main/) ----------------------------------------------------------
// A higher priority number wins. Stack sizes are in bytes.
#define AUDIO_TASK_CORE 1
#define AUDIO_TASK_PRIORITY 20
#define AUDIO_TASK_STACK_BYTES 4096

// The audio has a core to itself, so these share the other one
#define NOVELTY_TASK_CORE 0
#define NOVELTY_TASK_PRIORITY 10 // above the tempogram, which takes 15 ms at a time
#define NOVELTY_TASK_STACK_BYTES 4096
#define CONTROLS_TASK_CORE 0
#define CONTROLS_TASK_PRIORITY 7 // between the two: the beat goes first
#define CONTROLS_TASK_STACK_BYTES 4096
#define TEMPOGRAM_TASK_CORE 0
#define TEMPOGRAM_TASK_PRIORITY 5
#define TEMPOGRAM_TASK_STACK_BYTES 4096
#define DISPLAY_TASK_CORE 0
#define DISPLAY_TASK_PRIORITY 3 // below everything: it keeps the core busy while it sends
#define DISPLAY_TASK_STACK_BYTES 4096

// How much can wait between two tasks before some is dropped
#define LINK_BLOCKS 8  // audio to novelty: 25 ms
#define LINK_FRAMES 64 // novelty to tempogram: 393 ms

// ---- Asserts ----------------------------------------------------------------
static_assert(STFT_HOP_SAMPLES % AUDIO_BLOCK_SAMPLES == 0,
              "the STFT hop must be a whole number of audio blocks");
