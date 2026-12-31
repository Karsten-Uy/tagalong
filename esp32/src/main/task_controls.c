#include "app_config.h"
#include "controls_buttons.h"
#include "controls_knobs.h"
#include "controls_status.h"
#include "controls_tempo.h"
#include "driver_control.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "tasks.h"
#include "tracker.h"

static const char *TAG = "controls";

// The notes in the order of the Note knob, for the position from controls_note_index
static const fx_note_t NOTES[CONTROLS_NOTE_COUNT] = {
    FX_NOTE_QUARTER,
    FX_NOTE_DOTTED_EIGHTH,
    FX_NOTE_EIGHTH,
    FX_NOTE_EIGHTH_TRIPLET,
};

// Only this task uses these
static pedal_settings_t settings; // what the player wants, sent to the other tasks
static controls_tempo_t tempo;
static controls_notes_t notes;
static controls_hold_t delay_switch;
static controls_hold_t tremolo_switch;
static controls_hold_t click_switch;
static controls_hold_t level_button;
static controls_repeat_t button_repeat; // one is enough: only one button can be read at a time
static controls_settled_t settled;
static controls_drift_lights_t drift_lights;
static int click_volume = CONTROLS_VOLUME_START;
static int output_db;           // the output gain
static bool volume_sets_output; // true: Volume - and + change output_db, not click_volume

/**
  Turn the positions of the four knobs into settings.

  @param pot   The position of each knob, 0 to 1
  @param down  Which switches are down now
 */
static void update_knobs(const float pot[DRIVER_CONTROL_POT_COUNT],
                         const bool down[DRIVER_CONTROL_SWITCH_COUNT])
{
    // Each knob has its own curve, so that its whole turn is useful
    settings.mix = controls_mix(pot[DRIVER_CONTROL_POT_MIX]);
    settings.feedback = controls_feedback(pot[DRIVER_CONTROL_POT_FEEDBACK]);
    settings.depth = controls_knob(pot[DRIVER_CONTROL_POT_DEPTH]);

    // Turning Note while Delay or Tremolo is down sets only that effect's note. The press was
    // for that, so it must not also turn the effect on or off, or change the order
    if (controls_notes_update(&notes, pot[DRIVER_CONTROL_POT_NOTE],
                              down[DRIVER_CONTROL_SWITCH_DELAY],
                              down[DRIVER_CONTROL_SWITCH_TREMOLO])) {
        controls_hold_cancel(&delay_switch);
        controls_hold_cancel(&tremolo_switch);
    }
    settings.delay_note = NOTES[notes.delay];
    settings.tremolo_note = NOTES[notes.tremolo];
}

/**
  Act on the footswitches: on each press and release, and on a long press.

  @param down         Which switches are down now
  @param now_ms       The time
  @param tracked_bpm  The tracker's tempo, or 0
 */
static void update_switches(const bool down[DRIVER_CONTROL_SWITCH_COUNT], uint32_t now_ms,
                            float tracked_bpm)
{
    // The switches at the last call
    static bool was_down[DRIVER_CONTROL_SWITCH_COUNT];

    // Find the switches that changed since then. Each press must count once, not on every call for
    // as long as a foot is on the switch
    bool pressed[DRIVER_CONTROL_SWITCH_COUNT];
    bool released[DRIVER_CONTROL_SWITCH_COUNT];
    for (int i = 0; i < DRIVER_CONTROL_SWITCH_COUNT; i++) {
        pressed[i] = down[i] && !was_down[i];
        released[i] = !down[i] && was_down[i];
        was_down[i] = down[i];
    }

    // Delay and Tremolo: on or off. They act on the release, because until then the press could
    // still become a long one, or be for turning the Note knob
    if (pressed[DRIVER_CONTROL_SWITCH_DELAY]) {
        controls_hold_press(&delay_switch, now_ms);
    }
    if (pressed[DRIVER_CONTROL_SWITCH_TREMOLO]) {
        controls_hold_press(&tremolo_switch, now_ms);
    }
    if (released[DRIVER_CONTROL_SWITCH_DELAY]) {
        if (controls_hold_release(&delay_switch)) {
            settings.delay_on = !settings.delay_on;
        }
    }
    if (released[DRIVER_CONTROL_SWITCH_TREMOLO]) {
        if (controls_hold_release(&tremolo_switch)) {
            settings.tremolo_on = !settings.tremolo_on;
        }
    }

    // Kept down: put that effect first. Look on every call, because time passes while the switch
    // does not change
    if (controls_hold_check(&delay_switch, now_ms)) {
        settings.tremolo_first = false;
    } else if (controls_hold_check(&tremolo_switch, now_ms)) {
        settings.tremolo_first = true;
    }

    // Tap: acts on the press, because that is when the beat is. If the tap set the tempo, count it,
    // so that the beat moves to this tap
    if (pressed[DRIVER_CONTROL_SWITCH_TAP]) {
        if (controls_tempo_tap(&tempo, now_ms, tracked_bpm)) {
            settings.beat.tap_count++;
        }
    } else if (released[DRIVER_CONTROL_SWITCH_TAP]) {
        controls_tempo_release(&tempo);
    }

    // Click: acts on the release, because until then it could still become a long press, which does
    // something else
    if (pressed[DRIVER_CONTROL_SWITCH_CLICK]) {
        controls_hold_press(&click_switch, now_ms);
    } else if (released[DRIVER_CONTROL_SWITCH_CLICK]) {
        if (controls_hold_release(&click_switch)) {
            settings.click_on = !settings.click_on;
        }
    }

    // The other long presses. Look on every call: time passes while the switch does not change.
    // Tap: hold the tempo, or follow the playing again
    controls_tempo_check_hold(&tempo, now_ms, tracked_bpm);

    // Click: forget the beat and listen again. Skip the update then, or it would remember the tempo
    // that was just thrown away
    if (controls_hold_check(&click_switch, now_ms)) {
        controls_tempo_listen_again(&tempo);
        settings.reset_count++;
    } else {
        controls_tempo_update(&tempo, tracked_bpm);
    }
}

/**
  One step of Volume - or +: the output gain or the click's volume, whichever is chosen now.

  @param step  -1 or 1
 */
static void step_volume(int step)
{
    if (volume_sets_output) {
        output_db = controls_output_step(output_db, step);
        ESP_LOGI(TAG, "output gain %+d dB", output_db);
        return;
    }

    // Stay within 0 to CONTROLS_VOLUME_MAX
    int next = click_volume + step;
    if (next >= 0 && next <= CONTROLS_VOLUME_MAX)
        click_volume = next;
    ESP_LOGI(TAG, "click volume %d", click_volume);
}

/**
  Act on the Level button. A short press changes the output mode, and a long one lets Volume - and
  + set the output gain. The next short press only ends that.

  @param pressed   It went down since the last call
  @param released  It came up since the last call
  @param now_ms    The time
 */
static void update_level_button(bool pressed, bool released, uint32_t now_ms)
{
    if (pressed) {
        controls_hold_press(&level_button, now_ms);
    } else if (released && controls_hold_release(&level_button)) {
        if (volume_sets_output) {
            volume_sets_output = false;
            ESP_LOGI(TAG, "Volume sets the click");
        } else {
            settings.output_mixed = !settings.output_mixed;
            ESP_LOGI(TAG, "output mode: %s", settings.output_mixed ? "mixed" : "split");
        }
    }

    // Look on every call: time passes while the button does not change
    if (controls_hold_check(&level_button, now_ms)) {
        volume_sets_output = true;
        ESP_LOGI(TAG, "Volume sets the output gain, now %+d dB", output_db);
    }
}

/**
  One step of a - or + button. Any other button does nothing.

  @param button       Which one
  @param tracked_bpm  The tracker's tempo, or 0
 */
static void step_button(driver_control_button_t button, float tracked_bpm)
{
    switch (button) {
    case DRIVER_CONTROL_BUTTON_VOLUME_DOWN:
        step_volume(-1);
        break;
    case DRIVER_CONTROL_BUTTON_VOLUME_UP:
        step_volume(1);
        break;
    // controls_tempo_nudge keeps to its own limits
    case DRIVER_CONTROL_BUTTON_BPM_DOWN:
        controls_tempo_nudge(&tempo, -1, tracked_bpm);
        break;
    case DRIVER_CONTROL_BUTTON_BPM_UP:
        controls_tempo_nudge(&tempo, 1, tracked_bpm);
        break;
    default: // Level, which has its own function, and None
        break;
    }
}

/**
  Act on the small side buttons: once when pressed, then repeating while kept down.

  @param button       The one that is down now
  @param now_ms       The time
  @param tracked_bpm  The tracker's tempo, or 0
 */
static void update_buttons(driver_control_button_t button, uint32_t now_ms, float tracked_bpm)
{
    // The button at the last call
    static driver_control_button_t last_button = DRIVER_CONTROL_BUTTON_NONE;

    // Level does not repeat, but it has a long press
    bool level_down = button == DRIVER_CONTROL_BUTTON_LEVEL;
    bool level_was_down = last_button == DRIVER_CONTROL_BUTTON_LEVEL;
    update_level_button(level_down && !level_was_down, !level_down && level_was_down, now_ms);

    // Something changed: stop repeating the last button. If another one is down now, step it
    // right away and start timing its repeats
    if (button != last_button) {
        controls_repeat_release(&button_repeat);
        if (button != DRIVER_CONTROL_BUTTON_NONE) {
            controls_repeat_press(&button_repeat, now_ms);
            step_button(button, tracked_bpm);
        }
        last_button = button; // also when it is NONE, so that the same button can be pressed again
    }

    // Still down for long enough: step again. Look on every call, because time passes while the
    // button does not change
    if (controls_repeat_check(&button_repeat, now_ms)) {
        step_button(button, tracked_bpm);
    }
}

/**
  Set every light.

  @param now_ms   The time
  @param tracked  What the tracker hears
  @param beat     The beat that the effects use
 */
static void update_lights(uint32_t now_ms, const tracker_output_t *tracked,
                          const beat_clock_output_t *beat)
{
    // These show what the player switched on
    driver_control_set_led(DRIVER_CONTROL_LED_DELAY, settings.delay_on ? 1.0f : 0.0f);
    driver_control_set_led(DRIVER_CONTROL_LED_TREMOLO, settings.tremolo_on ? 1.0f : 0.0f);
    driver_control_set_led(DRIVER_CONTROL_LED_CLICK, settings.click_on ? 1.0f : 0.0f);
    driver_control_set_led(DRIVER_CONTROL_LED_HOLD, settings.beat.held ? 1.0f : 0.0f);

    // running: there is a real tempo, not only the starting one
    // locked:  the pedal follows somebody who is playing now. active alone is not enough: the beat
    //          carries on for a moment after the playing stops
    bool running = settings.beat.held || tracked->active;
    bool locked = tracked->active && tracked->state == TRACKER_PLAYING;

    // Beat: flashes with the beat that the effects use, which is not the tracker's while the tempo
    // is held. A held tempo cannot get lost, so it is always sure
    bool sure = settings.beat.held || locked;
    float brightness = controls_beat_light(running, sure, beat->phase, beat->bpm);
    driver_control_set_led(DRIVER_CONTROL_LED_BEAT, brightness);

    // Following has ended: forget the settled tempo, so that the next time starts fresh
    if (settings.beat.held || !running) {
        settled = (controls_settled_t){0};
    }

    // The tempo to compare the playing with: the held one, or while following, the player's own
    // steady tempo. Not the tracker's: that is the playing, so there would never be any drift
    float reference = 0.0f;
    if (settings.beat.held) {
        reference = settings.beat.held_bpm;
    } else if (locked) {
        reference = controls_settled_update(&settled, now_ms, tracked->bpm);
    }

    // Slower and Faster: only while locked, or there is no playing to compare. Update them on every
    // call, so that they also go off
    float drift = locked ? controls_drift(tracked->bpm, reference) : 0.0f;
    int side = controls_drift_lights_update(&drift_lights, locked, drift);
    driver_control_set_led(DRIVER_CONTROL_LED_SLOWER, side < 0 ? 1.0f : 0.0f);
    driver_control_set_led(DRIVER_CONTROL_LED_FASTER, side > 0 ? 1.0f : 0.0f);
}

/**
  Reads the knobs and switches every CONTROLS_READ_MS, shares what they mean, and sets the
  lights.

  @param arg  The task_links_t
 */
static void controls_task(void *arg)
{
    task_links_t *links = arg;
    TickType_t woke = xTaskGetTickCount();

    // Outside the loop: a peek at an empty link leaves them as they are. The beat's bpm must be
    // above 0, because the Beat light divides by it
    tracker_output_t tracked = {0};
    beat_frame_t newest = {.beat.bpm = TEMPO_MIN_BPM};

    while (1) {
        // Counts from the last time it woke, so the work below does not make the pace slower
        xTaskDelayUntil(&woke, pdMS_TO_TICKS(CONTROLS_READ_MS));
        uint32_t now_ms = (uint32_t)(esp_timer_get_time() / 1000);

        // If the read failed, state is not complete, so try again next time
        driver_control_state_t state;
        if (driver_control_read(&state) != ESP_OK)
            continue;

        // The newest tempo and beat, without waiting for them. Without a beat, the tracker's bpm
        // means nothing, so use 0, which the controls functions take as no beat
        xQueuePeek(links->tempo, &tracked, 0);
        xQueuePeek(links->beat, &newest, 0);
        float tracked_bpm = tracked.active ? tracked.bpm : 0.0f;

        // What the player does. This changes settings, tempo, click_volume and
        // output_db
        update_knobs(state.pot, state.switch_down);
        update_switches(state.switch_down, now_ms, tracked_bpm);
        update_buttons(state.button, now_ms, tracked_bpm);

        // Put the results in settings, and share a copy of it. Overwriting never waits, and only
        // the newest settings matter
        settings.click_level = controls_click_level(click_volume);
        settings.output_gain = controls_output_gain(output_db);
        settings.output_db = output_db;
        settings.volume_sets_output = volume_sets_output;
        settings.beat.held = tempo.held;
        settings.beat.held_bpm = tempo.held_bpm;
        settings.beat.start_bpm = tempo.start_bpm;
        settings.hint_bpm = tempo.hint_bpm;
        xQueueOverwrite(links->settings, &settings);

        // Last, because the lights show the new settings
        update_lights(now_ms, &tracked, &newest.beat);
    }
}

esp_err_t task_controls_start(task_links_t *links)
{
    controls_tempo_init(&tempo);

    // Create the task
    BaseType_t ok =
        xTaskCreatePinnedToCore(controls_task, "controls", CONTROLS_TASK_STACK_BYTES, links,
                                CONTROLS_TASK_PRIORITY, NULL, CONTROLS_TASK_CORE);
    return ok == pdPASS ? ESP_OK : ESP_ERR_NO_MEM;
}
