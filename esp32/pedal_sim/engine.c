/*

The pedal's audio path on a computer: the components the board runs, with the same settings,
called one after another instead of from FreeRTOS tasks. gui.py builds this as a DLL.

What the firmware does not have yet is prototyped here: the held tempo, the click, fading the
effects out without a beat, and jumping to a new delay time instead of gliding.

*/

#include "app_config.h"
#include "dsp_math.h"
#include "fx_delay.h"
#include "fx_tremolo.h"
#include "novelty.h"
#include "tempogram.h"
#include "tracker.h"
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define EXPORT __declspec(dllexport)

#define CLICK_FREQ_HZ   1000.0f
#define CLICK_TAU_SEC   0.01f
#define JUMP_MIN_CHANGE 0.05f // a bigger change of delay time than this jumps; a smaller one glides
#define JUMP_FADE_SEC   0.05f

// Same order as Controls in gui.py
typedef struct {
    float   input_gain;
    float   mix;
    float   feedback;
    float   depth;
    float   click_level;    // loudest sample of the click
    int32_t note;           // fx_note_t
    int32_t delay_on;
    int32_t tremolo_on;
    int32_t click_on;
    int32_t separate_click; // 1: guitar on the left, click on the right. 0: both on both
    int32_t held;
    float   held_bpm;
    float   tap_phase;      // where in the beat the held clock should be, when tap_count changes
    int32_t tap_count;
    int32_t fade_when_lost; // 1: no beat, no effects
    int32_t jump;           // 1: jump to a new delay time. 0: glide, as fx_delay does now
} controls_t;

// Same order as Status in gui.py
typedef struct {
    int32_t state;       // tracker_fsm_state_t
    int32_t active;      // the tracker has a beat
    float   tracked_bpm;
    int32_t running;     // there is a beat, tracked or held
    float   bpm;         // of that beat
    float   phase;
    float   peak;        // loudest input sample of this call; 1 is clipping
} status_t;

typedef struct {
    novelty_t       *novelty;
    tempogram_t     *tempogram;
    tracker_t       *tracker;
    tracker_output_t beat;
    uint32_t         frames;
    float            last_phase;

    bool    held;
    double  held_phase; // a float drifts by 0.01% here
    int32_t tap_count;

    fx_delay_t   *delay[2]; // one plays. The other takes over when the delay time jumps
    int           current;
    float         delay_beats_sec; // delay time the current one was last set to
    float         fade;            // 0 to 1: how far the current one has faded in
    fx_tremolo_t *tremolo;

    int since_click; // samples, or -1 when there is none
    int click_wait;  // samples until the next tracked beat's click, or -1
} engine_t;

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
    const fx_delay_config_t delay_config = {
        .sample_rate_hz = AUDIO_SAMPLE_RATE_HZ,
        .tempo_min_bpm  = TEMPO_MIN_BPM,
    };
    const fx_tremolo_config_t tremolo_config = {.sample_rate_hz = AUDIO_SAMPLE_RATE_HZ};

    engine_t *e = calloc(1, sizeof(*e));
    if (e == NULL) return NULL;
    e->novelty     = novelty_create(&novelty_config);
    e->tempogram   = tempogram_create(&tempogram_config);
    e->tracker     = tracker_create(&tracker_config);
    e->delay[0]    = fx_delay_create(&delay_config);
    e->delay[1]    = fx_delay_create(&delay_config);
    e->tremolo     = fx_tremolo_create(&tremolo_config);
    e->fade        = 1.0f;
    e->last_phase  = -1.0f;
    e->since_click = -1;
    e->click_wait  = -1;
    if (!e->novelty || !e->tempogram || !e->tracker || !e->delay[0] || !e->delay[1] || !e->tremolo)
        return NULL;
    return e;
}

/**
  Follow the beat of one block. The same steps as task_novelty.c and task_tempogram.c, except
  that a measurement is used at once and not a few frames later.
 */
static void follow(engine_t *e, const float *block)
{
    float value;
    if (!novelty_process(e->novelty, block, AUDIO_BLOCK_SAMPLES, &value)) return;

    tracker_tick(e->tracker, value, &e->beat);
    if (e->frames++ % TEMPOGRAM_UPDATE_FRAMES == 0 && e->beat.state == TRACKER_SILENT) {
        tempogram_reset(e->tempogram);
    }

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
        tracker_update(e->tracker, &tracker_meas, &e->beat);
    }
}

/**
  Run the delay. For a big change of delay time, start the other delay at the new time, empty,
  and fade over to it.
 */
static void run_delay(engine_t *e, const controls_t *c, bool running, float bpm, float *block)
{
    static const float beats[FX_NOTE_COUNT] = {4.0f, 2.0f, 1.0f, 0.75f, 0.5f, 1.0f / 3.0f, 0.25f};
    bool  fading   = e->fade < 1.0f;
    float time_sec = beats[c->note] * 60.0f / bpm;
    bool  jump     = c->jump && fabsf(time_sec / e->delay_beats_sec - 1.0f) > JUMP_MIN_CHANGE;

    if (jump && !fading) e->current = !e->current;
    for (int i = 0; i < 2; i++) {
        fx_delay_set_mix(e->delay[i], c->mix);
        fx_delay_set_feedback(e->delay[i], c->feedback);
        fx_delay_set_enabled(e->delay[i], c->delay_on && (running || !c->fade_when_lost));
    }
    // While fading, keep the time as it is: another jump has to wait for the fade
    if (!(jump && fading)) {
        fx_delay_set_bpm(e->delay[e->current], bpm);
        fx_delay_set_note(e->delay[e->current], c->note);
        e->delay_beats_sec = time_sec;
    }
    if (jump && !fading) {
        fx_delay_reset(e->delay[e->current]);
        e->fade = 0.0f;
    }

    float old[AUDIO_BLOCK_SAMPLES];
    bool  mix_old = e->fade < 1.0f;
    if (mix_old) fx_delay_process(e->delay[!e->current], block, old, AUDIO_BLOCK_SAMPLES);
    fx_delay_process(e->delay[e->current], block, block, AUDIO_BLOCK_SAMPLES);
    for (int i = 0; mix_old && i < AUDIO_BLOCK_SAMPLES; i++) {
        block[i] = old[i] + e->fade * (block[i] - old[i]);
        e->fade  = fminf(1.0f, e->fade + 1.0f / (JUMP_FADE_SEC * AUDIO_SAMPLE_RATE_HZ));
    }
}

/**
  Move the held clock on by one block, and make the click, on the held or the tracked beat.

  @param click  Filled with the click, silent if it is off
 */
static void run_held_clock(engine_t *e, const controls_t *c, float *click)
{
    double step = c->held_bpm / 60.0 / AUDIO_SAMPLE_RATE_HZ;
    for (int i = 0; i < AUDIO_BLOCK_SAMPLES; i++) {
        if (e->held) {
            e->held_phase += step;
            if (e->held_phase >= 1.0) {
                e->held_phase -= 1.0;
                if (c->click_on) e->since_click = 0;
            }
        }
        if (e->click_wait >= 0 && e->click_wait-- == 0 && c->click_on && !e->held) e->since_click = 0;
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
  @param out          Filled with num_samples left and right pairs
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
        follow(e, block);

        // Holding starts from the tracked beat, and a tap moves it
        if (c->held && !e->held && e->beat.active) e->held_phase = dsp_wrap_phase(e->beat.phase);
        if (c->tap_count != e->tap_count) e->held_phase = dsp_wrap_phase(c->tap_phase);
        e->held      = c->held;
        e->tap_count = c->tap_count;

        bool  running = e->held || e->beat.active;
        float bpm     = e->held ? c->held_bpm : e->beat.active ? e->beat.bpm : status->bpm;
        float phase   = e->held ? (float)e->held_phase : e->beat.phase;
        if (bpm <= 0.0f) bpm = 120.0f; // nothing heard yet: what the effects start with
        if (e->delay_beats_sec <= 0.0f) e->delay_beats_sec = 0.25f;

        run_delay(e, c, running, bpm, block);

        fx_tremolo_set_note(e->tremolo, c->note);
        fx_tremolo_set_depth(e->tremolo, c->depth);
        fx_tremolo_set_enabled(e->tremolo, c->tremolo_on && (running || !c->fade_when_lost));
        fx_tremolo_set_bpm(e->tremolo, bpm);
        if (running && phase != e->last_phase) {
            fx_tremolo_set_phase(e->tremolo, phase);
            e->last_phase = phase;
        }
        fx_tremolo_process(e->tremolo, block, block, AUDIO_BLOCK_SAMPLES);

        run_held_clock(e, c, click);
        for (int i = 0; i < AUDIO_BLOCK_SAMPLES; i++) {
            float mixed = dsp_clamp(block[i] + click[i], -1.0f, 1.0f);
            out[2 * (start + i)]     = c->separate_click ? block[i] : mixed;
            out[2 * (start + i) + 1] = c->separate_click ? click[i] : mixed;
        }

        status->state       = e->beat.state;
        status->active      = e->beat.active;
        status->tracked_bpm = e->beat.bpm;
        status->running     = running;
        status->bpm         = bpm;
        status->phase       = e->held ? (float)e->held_phase : e->beat.phase;
    }
}
