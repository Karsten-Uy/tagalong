#pragma once

/*
  Settings for this device: pins, rates and task setup.

  Only files in main/ include this. Pass values to components through their
  config structs. Algorithm constants (STFT size, tempo range, ...) belong in
  the component that uses them.
*/

// ---- driver_audio -----------------------------------------------------------
#define AUDIO_SAMPLE_RATE_HZ    44100
#define AUDIO_BLOCK_SAMPLES     128  // 2.9 ms per block
#define AUDIO_DMA_BLOCKS        3    // blocks queued for output; fewer = less delay
#define AUDIO_AUTO_CLEAR        true // play silence when late, not old audio
#define AUDIO_WRITE_TIMEOUT_MS  100  // longer wait than this means output has stopped

#define AUDIO_PIN_BCLK          15
#define AUDIO_PIN_LRCK          16
#define AUDIO_PIN_DOUT          17

// ---- driver_controls --------------------------------------------------------

// ---- driver_midi ------------------------------------------------------------

// ---- Tasks (main/) ----------------------------------------------------------
// A higher priority number wins. Stack sizes are in bytes.
#define AUDIO_TASK_CORE         1
#define AUDIO_TASK_PRIORITY     20
#define AUDIO_TASK_STACK_BYTES  4096
