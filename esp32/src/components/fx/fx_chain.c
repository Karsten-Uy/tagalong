#include "fx_chain.h"
#include "dsp_math.h"
#include "fx_priv.h"
#include <stdlib.h>

struct fx_chain {
    fx_delay_t *delay;
    fx_tremolo_t *tremolo;

    bool tremolo_first;        // the order in use now
    bool tremolo_first_wanted; // the order to change to, once it is silent
    float volume;              // 0 = silent, 1 = normal. Only below 1 around a change
    float fade_step;           // how much volume moves per sample
};

// ---- Helpers ----------------------------------------------------------------

/**
  Fade some audio.

  @param in           Input samples
  @param out          Filled with num_samples faded samples. May be the same as in
  @param num_samples  Number of samples
  @param volume       The volume before the first sample, 0 to 1
  @param step         How much the volume moves per sample
  @return The volume at the last sample
 */
static float fx_chain_fade(const float *in, float *out, int num_samples, float volume, float step)
{
    for (int i = 0; i < num_samples; i++) {
        volume = dsp_clamp(volume + step, 0.0f, 1.0f);
        out[i] = in[i] * volume;
    }
    return volume;
}

// ---- Public functions -------------------------------------------------------

fx_chain_t *fx_chain_create(const fx_chain_config_t *config)
{
    if (config->sample_rate_hz <= 0 || config->delay == NULL || config->tremolo == NULL)
        return NULL;

    fx_chain_t *chain = calloc(1, sizeof(*chain));
    if (chain == NULL)
        return NULL;

    chain->delay = config->delay;
    chain->tremolo = config->tremolo;
    chain->volume = 1.0f;
    chain->fade_step = 1.0f / (CHAIN_FADE_SEC * (float)config->sample_rate_hz);
    return chain;
}

void fx_chain_destroy(fx_chain_t *chain) { free(chain); }

void fx_chain_set_tremolo_first(fx_chain_t *chain, bool tremolo_first)
{
    chain->tremolo_first_wanted = tremolo_first;
}

void fx_chain_process(fx_chain_t *chain, const float *in, float *out, int num_samples)
{
    // Only change the order in silence, because the sound jumps when it changes
    if (chain->volume <= 0.0f)
        chain->tremolo_first = chain->tremolo_first_wanted;

    // Fade out while another order is wanted, and back in once it is in use. After reaching 0 in
    // the middle of a block, it stays silent until the next one, which changes the order
    bool changing = chain->tremolo_first != chain->tremolo_first_wanted;
    float step = changing ? -chain->fade_step : chain->fade_step;

    // Fade what goes in too. The delay would otherwise record the jump, and repeat it as a pop
    fx_chain_fade(in, out, num_samples, chain->volume, step);

    // The second effect works on what the first one made
    if (chain->tremolo_first) {
        fx_tremolo_process(chain->tremolo, out, out, num_samples);
        fx_delay_process(chain->delay, out, out, num_samples);
    } else {
        fx_delay_process(chain->delay, out, out, num_samples);
        fx_tremolo_process(chain->tremolo, out, out, num_samples);
    }

    chain->volume = fx_chain_fade(out, out, num_samples, chain->volume, step);
}
