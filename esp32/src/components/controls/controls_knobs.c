#include "controls_knobs.h"
#include "controls_priv.h"
#include "dsp_math.h"
#include <math.h>

/**
  @param db  A change in loudness, in decibels
  @return The factor to multiply the sound by: 1 for 0 dB
 */
static float controls_db_to_gain(float db)
{
    return powf(10.0f, db / 20.0f); // the definition of a decibel
}

float controls_knob(float turn)
{
    return dsp_clamp((turn - KNOB_DEAD_ZONE) / (1 - 2 * KNOB_DEAD_ZONE), 0.0f, 1.0f);
}

float controls_mix(float turn) { return KNOB_MIX_MAX * controls_knob(turn); }

float controls_feedback(float turn)
{
    // Fully left is really off. The formula below would still give one very quiet repeat
    float feedback_turn = controls_knob(turn);
    if (feedback_turn == 0.0f)
        return 0.0f;

    // How many repeats to hear. As a power, equal turns multiply it by the same amount
    float repeats = powf(KNOB_REPEATS_MAX, feedback_turn);

    // Spread the whole fade evenly over them: this is how much quieter each one gets
    return controls_db_to_gain(REPEATS_FADE_DB / repeats);
}

int controls_note_index(float turn, int current)
{
    // The part of the turn that belongs to the current position. All parts are equally wide
    float position_low = current / (float)CONTROLS_NOTE_COUNT;
    float position_high = (current + 1.0f) / (float)CONTROLS_NOTE_COUNT;

    // Stay here until the knob is clearly past a border. Right on a border, a noisy reading
    // would otherwise switch back and forth
    if (turn >= position_low - NOTE_OVERLAP && turn <= position_high + NOTE_OVERLAP) {
        return current;
    }

    // Moved to another position: find the one that turn is in. Fully right still belongs to
    // the last one
    int position = (int)(turn * CONTROLS_NOTE_COUNT);
    return position < CONTROLS_NOTE_COUNT ? position : CONTROLS_NOTE_COUNT - 1;
}

bool controls_notes_update(controls_notes_t *notes, float turn, bool delay_down, bool tremolo_down)
{
    // A switch goes down: remember where the knob is, to notice when it is turned
    bool any_down = delay_down || tremolo_down;
    if (any_down && !notes->switch_down) {
        notes->down_turn = turn;
    }
    notes->switch_down = any_down;

    // Only when the knob reaches another position. Otherwise, letting go of a switch would make
    // both notes the same again
    int note_idx = controls_note_index(turn, notes->position);
    if (note_idx != notes->position) {
        notes->position = note_idx;
        // Each effect follows if its own switch is down, or if none is
        if (delay_down || !any_down) {
            notes->delay = note_idx;
        }
        if (tremolo_down || !any_down) {
            notes->tremolo = note_idx;
        }
    }

    // A small move is only noise, and must not spoil a normal press
    return any_down && fabsf(turn - notes->down_turn) > NOTE_TURNED;
}

float controls_click_level(int volume)
{
    // Volume 0 is really off. The formula below would only make it quiet
    if (volume == 0)
        return 0.0f;

    // Each step away from CONTROLS_VOLUME_START, up or down, is CLICK_STEP_DB. In dB, because
    // equal steps in dB sound equally big
    int steps = volume - CONTROLS_VOLUME_START;
    return CLICK_LEVEL_START * controls_db_to_gain(steps * CLICK_STEP_DB);
}

int controls_output_step(int db, int step)
{
    int next = db + step * CONTROLS_OUTPUT_DB_STEP;

    // At either end, stay where it is
    return next < CONTROLS_OUTPUT_DB_MIN || next > CONTROLS_OUTPUT_DB_MAX ? db : next;
}

float controls_output_gain(int db) { return controls_db_to_gain((float)db); }
