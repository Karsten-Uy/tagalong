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
    // TODO: add beats to beat_pos, then wrap. dsp_wrap_phase wraps to 0 to 1, so divide by
    // TREMOLO_WRAP_BEATS before it and multiply after it
    (void)tremolo;
    (void)beats;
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
    // TODO: return 1 when turned off

    // TODO: how far through the pulse this is, 0 to 1: beat_pos divided by the note's length
    // in beats, then dsp_wrap_phase

    // TODO: turn that into a dip: 0 on the pulse, 1 halfway. 0.5 * (1 - cosf(TWO_PI * phase))

    // TODO: return 1 - depth * dip
    (void)tremolo;
    (void)beat_pos;
    return 1.0f;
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

    // TODO: same steps as fx_delay_create, but with no buffer: check, calloc, fixed values
    // (smooth uses TREMOLO_SMOOTH_SEC), TREMOLO_DEFAULT_ settings, turned on, then reset
    (void)config;
    return NULL;
}

void fx_tremolo_reset(fx_tremolo_t *tremolo)
{
    // TODO: back to a beat, at full volume
    (void)tremolo;
}

void fx_tremolo_set_bpm(fx_tremolo_t *tremolo, float bpm)
{
    // TODO: same check as the delay
    (void)tremolo;
    (void)bpm;
}

void fx_tremolo_set_phase(fx_tremolo_t *tremolo, float phase)
{
    // TODO: how far off the beat is, going the shortest way round, -0.5 to 0.5:
    //   dsp_wrap_phase(phase - beat_pos + 0.5) - 0.5
    // Without the two 0.5s, being 0.1 ahead would move it 0.9 forward instead of 0.1 back

    // TODO: move by that much, instead of 0
    (void)phase;
    fx_tremolo_move(tremolo, 0.0f);
}

void fx_tremolo_set_note(fx_tremolo_t *tremolo, fx_note_t note)
{
    // TODO: same check as the delay
    (void)tremolo;
    (void)note;
}

void fx_tremolo_set_depth(fx_tremolo_t *tremolo, float depth)
{
    // TODO: limit to 0 to 1
    (void)tremolo;
    (void)depth;
}

void fx_tremolo_set_enabled(fx_tremolo_t *tremolo, bool enabled)
{
    // TODO
    (void)tremolo;
    (void)enabled;
}

void fx_tremolo_process(fx_tremolo_t *tremolo, const float *in, float *out, int num_samples)
{
    // TODO: beats per sample: beats per second (bpm / 60), divided by the sample rate
    float step = 0.0f;

    for (int n = 0; n < num_samples; n++) {
        // Worked out from the start of the block. Adding step to beat_pos on every sample
        // would round every time, because step is so small, and slowly drift off the beat
        float wanted = fx_tremolo_wanted_gain(tremolo, tremolo->beat_pos + (float)n * step);

        // TODO: move gain towards wanted by a share of what is left, like the delay's mix

        // TODO: output the input times gain, instead of only the input
        (void)wanted;
        out[n] = in[n];
    }

    // Move on to the start of the next block
    fx_tremolo_move(tremolo, (float)num_samples * step);
}
