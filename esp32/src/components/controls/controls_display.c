#include "controls_display.h"
#include "controls_priv.h"
#include <stdio.h>

void controls_display_update(controls_display_t *display, uint32_t now_ms,
                             const controls_display_input_t *input,
                             char text[CONTROLS_DISPLAY_TEXT_SIZE])
{
    // Notice changes on every call, also while another text is showing, so that each message starts
    // when its change happened
    if (display->last_mixed != input->output_mixed) {
        display->last_mixed = input->output_mixed;
        display->mode_on = true;
        display->mode_ms = now_ms;
    }
    if (display->last_clip_count != input->clip_count) {
        display->last_clip_count = input->clip_count;
        display->clip_on = true;
        display->clip_ms = now_ms;
    }
    if (display->last_tremolo_first != input->tremolo_first) {
        display->last_tremolo_first = input->tremolo_first;
        display->order_on = true;
        display->order_ms = now_ms;
    }

    // End the messages that have been on for long enough. The subtraction also works when the time
    // starts over at 0
    if (now_ms - display->mode_ms >= DISPLAY_MESSAGE_MS) {
        display->mode_on = false;
    }
    if (now_ms - display->clip_ms >= DISPLAY_MESSAGE_MS) {
        display->clip_on = false;
    }
    if (now_ms - display->order_ms >= DISPLAY_MESSAGE_MS) {
        display->order_on = false;
    }

    // Forget the old tracked tempo, so that the next one shows at once
    if (input->tracked_bpm == 0 || input->held) {
        display->shown_bpm = 0;
    }

    // The first one that is true wins
    if (display->mode_on) {
        snprintf(text, CONTROLS_DISPLAY_TEXT_SIZE, "%s", input->output_mixed ? "both" : "SPLt");
    } else if (display->order_on) {
        snprintf(text, CONTROLS_DISPLAY_TEXT_SIZE, "%s", input->tremolo_first ? "t-d" : "d-t");
    } else if (input->sets_output) {
        snprintf(text, CONTROLS_DISPLAY_TEXT_SIZE, "G%3d", input->output_db);
    } else if (display->clip_on) {
        snprintf(text, CONTROLS_DISPLAY_TEXT_SIZE, "%s", "CLIP");
    } else if (input->held) {
        snprintf(text, CONTROLS_DISPLAY_TEXT_SIZE, "%.0f", (double)input->held_bpm);
    } else if (input->tracked_bpm > 0.0f) {
        // Not on every call, or the last digit flickers
        if (display->shown_bpm == 0 || now_ms - display->bpm_ms >= DISPLAY_BPM_MS) {
            display->shown_bpm = input->tracked_bpm;
            display->bpm_ms = now_ms;
        }
        snprintf(text, CONTROLS_DISPLAY_TEXT_SIZE, "%.0f", (double)display->shown_bpm);
    } else if (now_ms % DISPLAY_BLINK_MS < DISPLAY_BLINK_ON_MS) {
        snprintf(text, CONTROLS_DISPLAY_TEXT_SIZE, "%.0f", (double)input->start_bpm);
    } else {
        // The dark part of the blink
        text[0] = '\0';
    }
}
