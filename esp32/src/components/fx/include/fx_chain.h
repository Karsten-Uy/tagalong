#pragma once
#include "fx_delay.h"
#include "fx_tremolo.h"
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
  Chain: runs the delay and the tremolo one after the other, in either order.

    delay first     the repeats pulse together with the playing
    tremolo first   the playing pulses, and the repeats can fill the gaps

  While both have the same note and the tempo is steady, the two orders sound the same: each repeat
  is then a whole number of pulses late. Not thread-safe: use a chain from one task only.
*/

typedef struct fx_chain fx_chain_t;

typedef struct {
    int sample_rate_hz;
    fx_delay_t *delay;     // both must exist for as long as the chain does
    fx_tremolo_t *tremolo;
} fx_chain_config_t;

/**
  Create a chain with the delay first. Allocates memory, so call it during setup.

  @param config  Settings; only needs to stay valid during this call
  @return The chain, or NULL if the settings are invalid or memory ran out
 */
fx_chain_t *fx_chain_create(const fx_chain_config_t *config);

/**
  Free the chain, but not its effects. Do not use it afterwards.

  @param chain  The chain, or NULL, which does nothing
 */
void fx_chain_destroy(fx_chain_t *chain);

/**
  Choose the order. A new order starts after a fade to silence of CHAIN_FADE_SEC, and then fades
  back in. Repeats that are already playing keep the sound that they had.

  @param chain          The chain
  @param tremolo_first  true: tremolo, then delay. false: delay, then tremolo
 */
void fx_chain_set_tremolo_first(fx_chain_t *chain, bool tremolo_first);

/**
  Run both effects on some audio.

  @param chain        The chain
  @param in           Input samples, -1 to 1
  @param out          Filled with num_samples output samples. May be the same as in
  @param num_samples  Number of samples
 */
void fx_chain_process(fx_chain_t *chain, const float *in, float *out, int num_samples);

#ifdef __cplusplus
}
#endif
