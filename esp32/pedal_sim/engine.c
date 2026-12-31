/*

The pedal's audio path on a computer: the components the board runs, with the same settings,
called one after another instead of from FreeRTOS tasks. gui.py builds this as a DLL.

What the firmware does not have yet is prototyped here: the click.

*/

#include "app_config.h"
#include "beat_clock.h"
#include "dsp_math.h"
#include "fx_chain.h"
#include "fx_delay.h"
#include "fx_tremolo.h"
#include "novelty.h"
#include "output.h"
#include "tempogram.h"
#include "tracker.h"
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define EXPORT __declspec(dllexport)

#define HINT_TOL        0.1f // a tracked tempo further than this from a new hint is wrong

#define CLICK_FREQ_HZ   1000.0f
#define CLICK_TAU_SEC   0.01f

// Same order as Controls in gui.py
typedef struct {
    float   input_gain;
    float   mix;
    float   feedback;
    float   depth;
    float   click_level;    // loudest sample of the click
    float   output_gain;    // for the guitar and the click; 1 = unchanged
    int32_t delay_note;     // fx_note_t
    int32_t tremolo_note;
    int32_t tremolo_first;  // the order of the effects
    int32_t delay_on;
    int32_t tremolo_on;
    int32_t click_on;
    int32_t held;
    int32_t output_mixed;   // the click on the left too, not only on the right
    float   held_bpm;
    float   start_bpm;      // used while there is no beat and nothing is held
    float   tap_phase;      // where in the beat our own clock should be, when tap_count changes
    int32_t tap_count;
    float   hint_bpm;       // the last tempo the player set, or 0. Tempos near it are preferred
    int32_t reset_count;    // one higher each time the player asks to listen again
} controls_t;

// Same order as Status in gui.py
typedef struct {
    int32_t state;       // tracker_fsm_state_t
    int32_t active;      // the tracker has a beat
    float   tracked_bpm;
    float   bpm;         // that the effects use, and where in its beat they are
    float   phase;
    float   peak;        // loudest input sample of this call; 1 is clipping
} status_t;

typedef struct {
    novelty_t       *novelty;
    tempogram_t     *tempogram;
    tracker_t       *tracker;
    tracker_output_t tracked;
    uint32_t         frames;
    float            hint_bpm;    // the last ones we acted on
    int32_t          reset_count;

    beat_clock_t       *beat_clock;
    beat_clock_output_t beat;       // what the effects and the click use
    float               last_phase;

    fx_delay_t   *delay;
    fx_tremolo_t *tremolo;
    fx_chain_t   *chain;
    output_t     *output;

    int since_click; // samples, or -1 when there is none
    int click_wait;  // samples until the next beat's click, or -1
} engine_t;

EXPORT void engine_destroy(engine_t *e)
{
    if (e == NULL) return;
    novelty_destroy(e->novelty);
    tempogram_destroy(e->tempogram);
    tracker_destroy(e->tracker);
    beat_clock_destroy(e->beat_clock);
    fx_chain_destroy(e->chain);
    fx_delay_destroy(e->delay);
    fx_tremolo_destroy(e->tremolo);
    output_destroy(e->output);
    free(e);
}

EXPORT engine_t *engine_create(void)
{
    const float frame_sec = (float)STFT_HOP_SAMPLES / AUDIO_SAMPLE_RATE_HZ;
    const novelty_config_t novelty_config = {.hop_samples = STFT_HOP_SAMPLES};
    const tempogram_config_t tempogram_config = {
        .frame_sec     = frame_sec,
        .update_frames = TEMPOGRAM_UPDATE_FRAMES,
        .tempo_min_bpm = TEMPO_MIN_BPM,
        .tempo_max_bpm = TEMPO_MAX_BPM,
    };
    const tracker_config_t tracker_config = {
        .frame_sec     = frame_sec,
        .update_frames = TEMPOGRAM_UPDATE_FRAMES,
        .tempo_min_bpm = TEMPO_MIN_BPM,
        .tempo_max_bpm = TEMPO_MAX_BPM,
        .on_level      = TRACKER_ON_LEVEL,
    };
    const beat_clock_config_t beat_clock_config = {.frame_sec = frame_sec};
    const fx_delay_config_t delay_config = {
        .sample_rate_hz = AUDIO_SAMPLE_RATE_HZ,
        .tempo_min_bpm  = TEMPO_MIN_BPM,
    };
    const fx_tremolo_config_t tremolo_config = {.sample_rate_hz = AUDIO_SAMPLE_RATE_HZ};

    const output_config_t output_config = {.sample_rate_hz = AUDIO_SAMPLE_RATE_HZ};

    engine_t *e = calloc(1, sizeof(*e));
    if (e == NULL) return NULL;
    e->novelty     = novelty_create(&novelty_config);
    e->tempogram   = tempogram_create(&tempogram_config);
    e->tracker     = tracker_create(&tracker_config);
    e->beat_clock  = beat_clock_create(&beat_clock_config);
    e->delay       = fx_delay_create(&delay_config);
    e->tremolo     = fx_tremolo_create(&tremolo_config);
    e->output      = output_create(&output_config);
    e->last_phase  = -1.0f;
    e->since_click = -1;
    e->click_wait  = -1;
    if (!e->novelty || !e->tempogram || !e->tracker || !e->beat_clock || !e->delay || !e->tremolo ||
        !e->output) {
        engine_destroy(e);
        return NULL;
    }

    const fx_chain_config_t chain_config = {
        .sample_rate_hz = AUDIO_SAMPLE_RATE_HZ,
        .delay          = e->delay,
        .tremolo        = e->tremolo,
    };
    e->chain = fx_chain_create(&chain_config);
    if (e->chain == NULL) {
        engine_destroy(e);
        return NULL;
    }
    return e;
}

// The tracker's beat, as beat_clock wants it
static beat_clock_tracked_t to_tracked(const tracker_output_t *out)
{
    return (beat_clock_tracked_t){.active = out->active, .beat = out->beat, .phase = out->phase, .bpm = out->bpm};
}

/**
  Act on a new hint, or on a request to listen again.
 */
static void apply_requests(engine_t *e, const controls_t *c)
{
    // Not while the tempo is held: every tap changes the hint, and nobody hears the tracker then
    if (!c->held && c->hint_bpm != e->hint_bpm) {
        e->hint_bpm = c->hint_bpm;
        tempogram_set_hint(e->tempogram, e->hint_bpm);
        // The tracker ignores half and double its own tempo, so it cannot correct itself
        if (e->tracked.active && e->hint_bpm > 0.0f &&
            fabsf(e->tracked.bpm / e->hint_bpm - 1.0f) > HINT_TOL) {
            tracker_reset(e->tracker);
        }
    }
    if (c->reset_count != e->reset_count) {
        e->reset_count = c->reset_count;
        tempogram_reset(e->tempogram);
        tracker_reset(e->tracker);
    }
}

/**
  Follow the beat of one block. The same steps as task_novelty.c and task_tempogram.c, except
  that a measurement is used at once and not a few frames later.
 */
static void follow(engine_t *e, const controls_t *c, const float *block)
{
    float value;
    if (!novelty_process(e->novelty, block, AUDIO_BLOCK_SAMPLES, &value)) return;

    apply_requests(e, c);
    tracker_tick(e->tracker, value, &e->tracked);
    if (e->frames++ % TEMPOGRAM_UPDATE_FRAMES == 0 && e->tracked.state == TRACKER_SILENT) {
        tempogram_reset(e->tempogram);
    }

    // Choose the beat to use: the tracker's, or our own
    const beat_clock_settings_t settings = {
        .held      = c->held,
        .held_bpm  = c->held_bpm,
        .start_bpm = c->start_bpm,
        .tap_count = (uint32_t)c->tap_count,
        .tap_phase = dsp_wrap_phase(c->tap_phase),
    };
    beat_clock_tracked_t tracked = to_tracked(&e->tracked);
    beat_clock_tick(e->beat_clock, &tracked, &settings, &e->beat);

    // Click one frame after the real beat, like midi_clock, so that the clicks stay even
    if (e->beat.beat) {
        float since_beat = e->beat.phase * 60.0f / e->beat.bpm * AUDIO_SAMPLE_RATE_HZ;
        e->click_wait    = (int)dsp_clamp(STFT_HOP_SAMPLES - since_beat, 0.0f, STFT_HOP_SAMPLES);
    }

    tempogram_measurement_t meas;
    if (tempogram_process(e->tempogram, value, &meas)) {
        const tracker_measurement_t tracker_meas = {
            .newest_frame      = meas.newest_frame,
            .centre_age_frames = meas.centre_age_frames,
            .centre_phase      = meas.centre_phase,
            .bpm               = meas.bpm,
        };
        bool jumped = tracker_update(e->tracker, &tracker_meas, &e->tracked);
        tracked     = to_tracked(&e->tracked);
        beat_clock_correct(e->beat_clock, &tracked, jumped, &e->beat);
    }
}

/**
  Make the click for one block. It waits for a real tempo, tracked or held, and never plays at
  the starting one.

  @param click  Filled with the click, silent if it is off
 */
static void make_click(engine_t *e, const controls_t *c, float *click)
{
    bool click_now = c->click_on && (c->held || e->beat.following);
    for (int i = 0; i < AUDIO_BLOCK_SAMPLES; i++) {
        if (e->click_wait >= 0 && e->click_wait-- == 0 && click_now) e->since_click = 0;
        click[i] = 0.0f;
        if (e->since_click >= 0) {
            float sec = (float)e->since_click++ / AUDIO_SAMPLE_RATE_HZ;
            click[i]  = c->click_level * expf(-sec / CLICK_TAU_SEC) * sinf(TWO_PI * CLICK_FREQ_HZ * sec);
            if (sec > 10.0f * CLICK_TAU_SEC) e->since_click = -1;
        }
    }
}

/**
  Run the pedal on some audio.

  @param in           Mono, -1 to 1
  @param out          Filled with num_samples left and right pairs. See output.h for what is on which side
  @param num_samples  A multiple of AUDIO_BLOCK_SAMPLES
 */
EXPORT void engine_process(engine_t *e, const controls_t *c, const float *in, float *out,
                           int num_samples, status_t *status)
{
    status->peak = 0.0f;
    for (int start = 0; start + AUDIO_BLOCK_SAMPLES <= num_samples; start += AUDIO_BLOCK_SAMPLES) {
        float block[AUDIO_BLOCK_SAMPLES], click[AUDIO_BLOCK_SAMPLES];
        for (int i = 0; i < AUDIO_BLOCK_SAMPLES; i++) {
            block[i]     = dsp_clamp(c->input_gain * in[start + i], -1.0f, 1.0f); // as the ADC does
            status->peak = fmaxf(status->peak, fabsf(block[i]));
        }
        follow(e, c, block);

        fx_delay_set_mix(e->delay, c->mix);
        fx_delay_set_feedback(e->delay, c->feedback);
        fx_delay_set_enabled(e->delay, c->delay_on);
        fx_delay_set_bpm(e->delay, e->beat.bpm);
        fx_delay_set_note(e->delay, c->delay_note);

        fx_tremolo_set_note(e->tremolo, c->tremolo_note);
        fx_tremolo_set_depth(e->tremolo, c->depth);
        fx_tremolo_set_enabled(e->tremolo, c->tremolo_on);
        fx_tremolo_set_bpm(e->tremolo, e->beat.bpm);
        if (e->beat.phase != e->last_phase) {
            fx_tremolo_set_phase(e->tremolo, e->beat.phase);
            e->last_phase = e->beat.phase;
        }

        fx_chain_set_tremolo_first(e->chain, c->tremolo_first);
        fx_chain_process(e->chain, block, block, AUDIO_BLOCK_SAMPLES);

        make_click(e, c, click);

        // From here on, block is the left side and click the right side, as in task_audio.c
        output_set_gain(e->output, c->output_gain);
        output_set_mixed(e->output, c->output_mixed);
        output_process(e->output, block, click, block, click, AUDIO_BLOCK_SAMPLES);
        for (int i = 0; i < AUDIO_BLOCK_SAMPLES; i++) {
            out[2 * (start + i)]     = block[i];
            out[2 * (start + i) + 1] = click[i];
        }

        status->state       = e->tracked.state;
        status->active      = e->tracked.active;
        status->tracked_bpm = e->tracked.bpm;
        status->bpm         = e->beat.bpm;
        status->phase       = e->beat.phase;
    }
}
