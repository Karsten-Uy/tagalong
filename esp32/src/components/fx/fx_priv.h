#pragma once
#include "fx_note.h"

/*
  The effects' parameters, tuned in model/fx.ipynb. Private to the fx component.
*/

// Length of each note in beats
static const float FX_NOTE_BEATS[FX_NOTE_COUNT] = {
    [FX_NOTE_WHOLE]          = 4.0f,
    [FX_NOTE_HALF]           = 2.0f,
    [FX_NOTE_QUARTER]        = 1.0f,
    [FX_NOTE_DOTTED_EIGHTH]  = 0.75f,
    [FX_NOTE_EIGHTH]         = 0.5f,
    [FX_NOTE_EIGHTH_TRIPLET] = 1.0f / 3.0f,
    [FX_NOTE_SIXTEENTH]      = 0.25f,
};
#define FX_NOTE_MAX_BEATS   4.0f   // the longest one above

// Delay
#define DELAY_MAX_STEP      0.01f  // most the delay time moves per sample; more bends the pitch
#define DELAY_SMOOTH_SEC    0.02f  // how fast mix, feedback and on/off reach a new value
#define DELAY_MAX_FEEDBACK  0.95f

// Settings a new delay starts with
#define DELAY_DEFAULT_BPM       120.0f
#define DELAY_DEFAULT_NOTE      FX_NOTE_QUARTER
#define DELAY_DEFAULT_MIX       0.5f
#define DELAY_DEFAULT_FEEDBACK  0.5f
