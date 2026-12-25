#include <assert.h>
#include "novelty.h"
#include "novelty_fft_priv.h"
#include "novelty_priv.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

// What is inside a novelty_t. Defined here and not in novelty.h, so that other
// components can only hold a pointer to one.
struct novelty {
    // Settings
    int   hop_samples;
    float window[STFT_WINDOW_SAMPLES]; // Hann window, worked out once in novelty_create

    // Audio waiting for the next frame
    float buffer[STFT_WINDOW_SAMPLES]; // oldest first
    int   buffer_count;                // samples in it so far

    // The newest frame's spectrum, and the one before it
    float spectrum[STFT_BINS];
    float prev_spectrum[STFT_BINS];
    bool  has_prev;                    // false until the first frame is done

    // Work space for FFT
    novelty_fft_t fft;
    float fft_data[2 * STFT_WINDOW_SAMPLES]; // re, im, re, im, ...

    // Local mean
    float recent_flux[MEAN_FRAMES];    // a ring buffer
    int   recent_index;                // where the next one goes
    int   recent_count;                // how many it holds, up to MEAN_FRAMES
};

// ---- Helpers ----------------------------------------------------------------

/**
  Step 1: how loud each frequency is in the buffered audio. Applies the Hann
  window, then the FFT. Fills novelty->spectrum with the magnitude of each bin.

  @param novelty  The novelty detector, with a full buffer; the buffer is not changed
 */
static void novelty_compute_spectrum(novelty_t *novelty)
{
    // Apply the Hann window. Audio has no imaginary part
    for (int i = 0; i < STFT_WINDOW_SAMPLES; i++) {
        novelty->fft_data[2 * i]     = novelty->buffer[i] * novelty->window[i];
        novelty->fft_data[2 * i + 1] = 0.0f;
    }

    novelty_fft_process(&novelty->fft, novelty->fft_data);

    // Loudness of each frequency
    for (int k = 0; k < STFT_BINS; k++) {
        float re = novelty->fft_data[2 * k];
        float im = novelty->fft_data[2 * k + 1];
        novelty->spectrum[k] = sqrtf(re * re + im * im);
    }
}

/**
  Step 2: log compression of novelty->spectrum, in place. Loud sounds are turned
  down more than quiet ones, so that a quiet note still counts.

  @param novelty  The novelty detector
 */
static void novelty_compress(novelty_t *novelty)
{
    // Compress in place to save space
    for (int i = 0; i < STFT_BINS; i++) {
        novelty->spectrum[i] = logf(1.0f + LOG_GAMMA * novelty->spectrum[i]);
    }
}

/**
  Step 3: how much louder the frequencies got since the last frame. Adds up the
  increases and ignores the decreases, because a note that fades is not a new one.
  Then keeps this spectrum as the previous one.

  @param novelty  The novelty detector
  @return The sum of the increases, 0 or above. 0 for the first frame
 */
static float novelty_compute_flux(novelty_t *novelty)
{
    float flux = 0.0f;
    for (int i = 0; i < STFT_BINS; i++) {
        // Add up only the increases (half-wave rectification)
        float rise = novelty->spectrum[i] - novelty->prev_spectrum[i];
        if (rise > 0.0f) flux += rise;

        // Keep this bin for the next frame to compare with
        novelty->prev_spectrum[i] = novelty->spectrum[i];
    }

    // The first frame had nothing to compare with
    if (!novelty->has_prev) {
        novelty->has_prev = true;
        return 0.0f;
    }

    return flux;
}

/**
  Step 4: subtract the average of the last MEAN_FRAMES values, this one included,
  so that only the peaks are left.

  @param novelty  The novelty detector
  @param flux     This frame's result from step 3
  @return How far flux is above the average, or 0 if it is below
 */
static float novelty_subtract_mean(novelty_t *novelty, float flux)
{
    // Add flux value to ring buffer
    novelty->recent_flux[novelty->recent_index] = flux;
    novelty->recent_index++;
    // handle overflow
    if (novelty->recent_index == MEAN_FRAMES) novelty->recent_index = 0;

    // ensure average count is true, even when there are less than 
    // MEAN_FRAMES entires
    if (novelty->recent_count < MEAN_FRAMES) novelty->recent_count++;

    // Get average, order doesn't matter so its fine to start at 0
    float sum = 0.0f;
    for (int i = 0; i < novelty->recent_count; i++) {
        sum += novelty->recent_flux[i];
    }
    float mean = sum / (float)novelty->recent_count;

    // Keep only what is above the average
    return fmaxf(flux - mean, 0.0f);
}

// ---- Public functions -------------------------------------------------------

novelty_t *novelty_create(const novelty_config_t *config)
{
    // Sanity Check
    if (config->hop_samples <= 0 || STFT_WINDOW_SAMPLES % config->hop_samples != 0) return NULL;

    // Allocate Novelty
    novelty_t *novelty = calloc(1, sizeof(*novelty));
    if (novelty == NULL) return NULL;

    // Prepare the struct
    novelty->hop_samples = config->hop_samples;
    novelty->has_prev     = false;

    // Work out the Hann window once here, because cosf is too slow to repeat on every frame
    for (int i = 0; i < STFT_WINDOW_SAMPLES; i++) {
        novelty->window[i] = 0.5f - 0.5f * cosf(TWO_PI * (float)i / STFT_WINDOW_SAMPLES);
    }

    // Prep other structures
    novelty_fft_init(&novelty->fft);

    return novelty;
}

bool novelty_process(novelty_t *novelty, const float *samples, int num_samples, float *value)
{
    // Blocks must fill the window exactly, so use a size that divides into the hop
    assert(num_samples >= 0 && novelty->buffer_count + num_samples <= STFT_WINDOW_SAMPLES);

    memcpy(&novelty->buffer[novelty->buffer_count], samples, (size_t)num_samples * sizeof(float));
    novelty->buffer_count += num_samples;

    // Wait for a whole window
    if (novelty->buffer_count < STFT_WINDOW_SAMPLES) return false;

    novelty_compute_spectrum(novelty);
    novelty_compress(novelty);
    float flux = novelty_compute_flux(novelty);
    *value = novelty_subtract_mean(novelty, flux);

    // Drop the oldest hop
    int keep = STFT_WINDOW_SAMPLES - novelty->hop_samples;
    memmove(novelty->buffer, &novelty->buffer[novelty->hop_samples], (size_t)keep * sizeof(float));
    novelty->buffer_count = keep;
    return true;
}
