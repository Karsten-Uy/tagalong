#pragma once

/*
  The numbers behind the controls, tuned in pedal_sim/controls.py. Private to the
  controls component. Times are in milliseconds.
*/

// Knobs
#define KNOB_MIX_MAX       0.6f  // the delay itself can go further, up to only repeats
#define KNOB_REPEATS_MAX   66.0f // until they have faded by REPEATS_FADE_DB
#define REPEATS_FADE_DB    -60.0f // this much quieter counts as gone
#define KNOB_DEAD_ZONE     0.02f // at each end, so that fully left is really 0
#define NOTE_OVERLAP       0.02f // how far past a border the Note knob must go before it changes

#define NOTE_TURNED        0.03f // the Note knob moved this far on purpose, and not from noise

// Click volume
#define CLICK_LEVEL_START  0.25f // loudness at CONTROLS_VOLUME_START
#define CLICK_STEP_DB      3.0f  // per volume step

// Buttons
#define HOLD_PRESS_MS      1000  // a switch kept down this long does its second job
#define REPEAT_AFTER_MS    500   // a side button kept down repeats after this long
#define REPEAT_EVERY_MS    100   // and then this often

// Tapping
#define TAP_TIMEOUT_MS     1500  // a longer gap starts a new count
#define TAP_MIN_MS         200   // a shorter one is the switch bouncing
#define TAP_RATIO_TOL      0.06f // how close to one of TAP_RATIOS, as a fraction of it
#define TAP_RATIOS         {0.5f, 2.0f} // the tracker's tempo, counted wrong

// Tempo
#define BPM_MIN            40.0f // what the BPM buttons can reach
#define BPM_MAX            300.0f
#define BPM_START          120.0f // at power-on, until there is a beat

// Settled tempo
#define SETTLE_RANGE       0.005f // steady: highest and lowest within this fraction
#define NEW_TEMPO          0.08f  // a sudden change this big is a new song, not drift

// Lights
#define DRIFT_ON           0.006f // slower or faster comes on at this much drift
#define DRIFT_OFF          0.004f // and goes off below this. Lower, so that it does not flicker
#define BEAT_FADE_SEC      0.08f  // how fast each flash of the beat light fades
#define BEAT_DIM           0.35f  // brightness of a flash when the beat may be lost

// Display
#define DISPLAY_MESSAGE_MS  1000 // how long a new output mode or CLIP stays on
#define DISPLAY_BPM_MS      1000 // how often a tracked tempo may change, or its last digit flickers
#define DISPLAY_BLINK_MS    1000 // from one blink of the starting tempo to the next
#define DISPLAY_BLINK_ON_MS 600  // how much of that it is on

// How often the histories in controls_status.h store a value
#define HISTORY_STEP_MS    100
