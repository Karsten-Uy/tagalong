#pragma once

/*
  The parameters of the hiss reduction. Private to the denoise component. Tuned by ear on the
  board, with integration_tests/audio_in_test.
*/

#define TREBLE_CUT_HZ     5000.0f // a guitar amp's speaker plays little above this

#define GATE_OPEN_LEVEL   0.00316f // -50 dB. The hiss measures about -61 dB
#define GATE_CLOSE_LEVEL  0.00221f // lower, so that a level in between does not make it flutter
#define GATE_LOWPASS_HZ   1000.0f  // most of a guitar is below this, and most of the hiss above it
#define GATE_ENVELOPE_SEC 0.05f    // how fast the measured level falls
#define GATE_FADE_IN_SEC  0.002f
#define GATE_FADE_OUT_SEC 0.15f
