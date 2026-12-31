#pragma once
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
  Output: the last step before the DAC. Sets how loud everything is, and which sound goes to
  which side.

    mode     left              right
    split    guitar            click
    mixed    guitar + click    click

  The gain changes the guitar and the click by the same amount. A soft limiter rounds off what is
  too loud, instead of cutting it off hard. Not thread-safe: use an output from one task only.
*/

typedef struct output output_t;

typedef struct {
    int sample_rate_hz;
} output_config_t;

/**
  Create an output in split mode, with a gain of 1. Allocates memory, so call it during setup.

  @param config  Settings; only needs to stay valid during this call
  @return The output, or NULL if the settings are invalid or memory ran out
 */
output_t *output_create(const output_config_t *config);

/**
  Free the output. Do not use it afterwards.

  @param output  The output, or NULL, which does nothing
 */
void output_destroy(output_t *output);

/**
  @param output  The output
  @param gain    What to multiply both sounds by: 1 = unchanged. Below 0 counts as 0. Fades to it
 */
void output_set_gain(output_t *output, float gain);

/**
  @param output  The output
  @param mixed   true: the left side gets the click too. false: split. Fades to it
 */
void output_set_mixed(output_t *output, bool mixed);

/**
  Make the sound for both sides. left and right must be different arrays, but each may be the
  same as guitar or click.

  @param output       The output
  @param guitar       The guitar with its effects, -1 to 1
  @param click        Only the click, -1 to 1
  @param left         Filled with num_samples samples, -1 to 1
  @param right        Filled with num_samples samples, -1 to 1
  @param num_samples  Number of samples
 */
void output_process(output_t *output, const float *guitar, const float *click, float *left,
                    float *right, int num_samples);

#ifdef __cplusplus
}
#endif
