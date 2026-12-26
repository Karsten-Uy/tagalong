#pragma once

/**
  Note lengths that an effect can be set to. How long one lasts depends on the
  tempo: a quarter note is one beat.
*/
typedef enum {
    FX_NOTE_WHOLE,
    FX_NOTE_HALF,
    FX_NOTE_QUARTER,
    FX_NOTE_DOTTED_EIGHTH,
    FX_NOTE_EIGHTH,
    FX_NOTE_EIGHTH_TRIPLET,
    FX_NOTE_SIXTEENTH,
    FX_NOTE_COUNT, // how many there are, not a note
} fx_note_t;
