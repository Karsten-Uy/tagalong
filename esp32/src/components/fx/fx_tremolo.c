#include "fx_tremolo.h"
#include "dsp_math.h"
#include "fx_priv.h"
#include <math.h>
#include <stdlib.h>

// What is inside an fx_tremolo_t. Defined here and not in fx_tremolo.h, so that
// other components can only hold a pointer to one.
struct fx_tremolo {
    // Fixed after fx_tremolo_create
    float sample_rate_hz;
    float smooth;    // share of the way to the wanted volume that each sample moves

    // Settings
    float     bpm;
    fx_note_t note;
    float     depth;
    bool      enabled;

    // Current values
    float beat_pos;  // beats, 0 to TREMOLO_WRAP_BEATS; whole numbers are on a beat
    float gain;      // volume right now
};

// ---- Helpers ----------------------------------------------------------------

/**
  Move the beat position, and wrap it to 0 to TREMOLO_WRAP_BEATS.

  @param tremolo  The tremolo
  @param beats    How far to move; can be negative
 */
static void fx_tremolo_move(fx_tremolo_t *tremolo, float beats)
{
    float cycles = (tremolo->beat_pos + beats) / TREMOLO_WRAP_BEATS;
    tremolo->beat_pos = dsp_wrap_phase(cycles) * TREMOLO_WRAP_BEATS;
}

/**
  The volume the tremolo wants at one position. A cosine: loudest on the pulse,
  quietest halfway to the next one.

  @param tremolo   The tremolo
  @param beat_pos  Position in beats
  @return 1 - depth to 1; always 1 when turned off
 */
static float fx_tremolo_wanted_gain(const fx_tremolo_t *tremolo, float beat_pos)
{
    if (!tremolo->enabled) return 1;

    // Determine where in the LFO the current phase is and determine what gain multiplier 
    // that is
    float lfo_phase = dsp_wrap_phase(beat_pos / FX_NOTE_BEATS[tremolo->note]);
    float dip       = 0.5f * (1.0f - cosf(TWO_PI*lfo_phase));
    return 1.0f - tremolo->depth*dip;
}

// ---- Public functions -------------------------------------------------------

fx_tremolo_t *fx_tremolo_create(const fx_tremolo_config_t *config)
{
    if (config->sample_rate_hz <= 0 ) return NULL;

    // Allocate Tremolo
    fx_tremolo_t *tremolo = calloc(1, sizeof(*tremolo));
    if (tremolo == NULL) return NULL;

    // Prepare the struct
    tremolo->sample_rate_hz    = (float)config->sample_rate_hz;
    tremolo->smooth            = -expm1f(-1.0f / (TREMOLO_SMOOTH_SEC * tremolo->sample_rate_hz));
    fx_tremolo_set_bpm(tremolo,TREMOLO_DEFAULT_BPM);
    fx_tremolo_set_note(tremolo,TREMOLO_DEFAULT_NOTE);
    fx_tremolo_set_depth(tremolo,TREMOLO_DEFAULT_DEPTH);
    fx_tremolo_set_enabled(tremolo, true);
    fx_tremolo_reset(tremolo);

    return tremolo;
}

void fx_tremolo_destroy(fx_tremolo_t *tremolo)
{
    free(tremolo);
}

void fx_tremolo_reset(fx_tremolo_t *tremolo)
{
    tremolo->beat_pos = 0.0f;
    tremolo->gain     = 1.0f;
}

void fx_tremolo_set_bpm(fx_tremolo_t *tremolo, float bpm)
{
    if (bpm <= 0.0f) return;
    tremolo->bpm = bpm;
}

void fx_tremolo_set_phase(fx_tremolo_t *tremolo, float phase)
{
    float err = dsp_wrap_phase(phase - tremolo->beat_pos + 0.5f) - 0.5f;
    fx_tremolo_move(tremolo, err);
}

void fx_tremolo_set_note(fx_tremolo_t *tremolo, fx_note_t note)
{
    if (note < 0 || note >= FX_NOTE_COUNT) return;
    tremolo->note = note;
}

void fx_tremolo_set_depth(fx_tremolo_t *tremolo, float depth)
{
    tremolo->depth = dsp_clamp(depth, 0.0f, 1.0f);
}

void fx_tremolo_set_enabled(fx_tremolo_t *tremolo, bool enabled)
{
    tremolo->enabled = enabled;
}

void fx_tremolo_process(fx_tremolo_t *tremolo, const float *in, float *out, int num_samples)
{
    // Determine current beats per sample
    float step = tremolo->bpm / 60.0f / tremolo->sample_rate_hz;

    for (int n = 0; n < num_samples; n++) {
        float wanted = fx_tremolo_wanted_gain(tremolo, tremolo->beat_pos + (float)n * step);

        // Move gain towards wanted by a share of what is left
        tremolo->gain += tremolo->smooth * (wanted - tremolo->gain);

        out[n] = in[n] * tremolo->gain;
    }

    // Move on to the start of the next block
    fx_tremolo_move(tremolo, (float)num_samples * step);
}
