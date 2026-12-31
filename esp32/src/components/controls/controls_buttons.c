#include "controls_buttons.h"
#include "controls_priv.h"

// ---- Hold: a short or a long press ------------------------------------------

void controls_hold_press(controls_hold_t *hold, uint32_t now_ms)
{
    hold->down = true;
    hold->down_since_ms = now_ms;
}

bool controls_hold_release(controls_hold_t *hold)
{
    bool was_short = hold->down;
    hold->down = false;
    return was_short;
}

void controls_hold_cancel(controls_hold_t *hold) { hold->down = false; }

bool controls_hold_check(controls_hold_t *hold, uint32_t now_ms)
{
    // Not down or not down for long enough
    if (!hold->down || now_ms - hold->down_since_ms < HOLD_PRESS_MS)
        return false;

    // Only once per press, and the release must not count as a short one
    hold->down = false;
    return true;
}

// ---- Repeat: acts again while kept down -------------------------------------

void controls_repeat_press(controls_repeat_t *repeat, uint32_t now_ms)
{
    repeat->down = true;
    repeat->next_ms = now_ms + REPEAT_AFTER_MS;
}

void controls_repeat_release(controls_repeat_t *repeat) { repeat->down = false; }

bool controls_repeat_check(controls_repeat_t *repeat, uint32_t now_ms)
{
    // Not down or not down for long enough
    if (!repeat->down || (int32_t)(now_ms - repeat->next_ms) < 0)
        return false;

    // Indicate that it is time to act and increment next_ms for the next increment
    repeat->next_ms += REPEAT_EVERY_MS;
    return true;
}
