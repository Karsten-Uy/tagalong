#include "click.h"
#include "click_priv.h"
#include "dsp_math.h"
#include <math.h>
#include <stdlib.h>

// What is inside a click_t. Defined here and not in click.h, so that other components can only
// hold a pointer to one.
struct click {
    float sample_rate_hz;
    float delay_samples; // from a beat to its click

    // The sound of one click. It is always the same, so it is worked out once and then replayed
    float *sound; // sound_samples values, between -1 and 1
    int sound_samples;

    // Settings
    bool enabled; // false: start no new clicks
    float level;  // for the next click

    // Where we are: first wait counts down to a click, then pos goes through its sound
    int wait;            // samples until the next click starts, or -1 for none planned
    int pos;             // next sample of sound to play, or -1 when silent
    float playing_level; // the level when this click started
};

// ---- Helpers ----------------------------------------------------------------

/**
  Work out the sound of one click: a sine at CLICK_FREQ_HZ that fades out. Slow, because of sinf
  and expf, so only used during setup.

    sine  x  fade  =  sound

  @param click  The click, with sound, sound_samples and sample_rate_hz set
 */
static void click_make_sound(click_t *click)
{
    for (int i = 0; i < click->sound_samples; i++) {

        // Seconds since the start of the click
        float cur_time = i / click->sample_rate_hz;

        // One full wave for each TWO_PI, so CLICK_FREQ_HZ waves per second
        float sine_val = sinf(TWO_PI * CLICK_FREQ_HZ * cur_time);

        // 1 at the start, falling towards 0. By CLICK_LENGTH_SEC nothing is left to hear
        float fade = expf(-cur_time / CLICK_TAU_SEC);

        click->sound[i] = sine_val * fade;
    }
}

/**
  Work out what the click sounds like at this sample, and move on by one. wait counts down to
  the start of a click. pos is the index in sound of the sample to play next, like the playhead
  of a recorder. With wait at 2 and a sound of only 3 samples, A B C:

    call         1    2    3    4    5    6
    wait before  2    1    0   -1   -1   -1
    pos after   -1   -1    1    2   -1   -1
    returns      0    0    A    B    C    0

  Both are kept in the struct, because a click can start anywhere in a block and lasts for
  many blocks.

  @param click  The click
  @return The click's sound at this sample, 0 when it is silent
 */
static float click_next_sample(click_t *click)
{
    // Step 1: the countdown to a planned click
    if (click->wait == 0) {
        // The click starts at this sample. Stop the countdown, or it would start again at every
        // sample. Also when turned off, or the click would sound once it is turned on, off the beat
        click->wait = -1;

        // Copy the level, so that a new one does not change the loudness in mid-click
        if (click->enabled) {
            click->pos = 0;
            click->playing_level = click->level;
        }
    } else if (click->wait > 0) {
        click->wait--;
    }

    // Step 2: silent, so there is nothing to play. A click that started in step 1 goes on
    // to step 3, so its first sample is not late
    if (click->pos < 0)
        return 0.0f;

    // Step 3: play this sample and move on to the next. After the last one, go back to silent
    float out = click->sound[click->pos] * click->playing_level;
    click->pos++;
    if (click->pos >= click->sound_samples)
        click->pos = -1;
    return out;
}

// ---- Public functions -------------------------------------------------------

click_t *click_create(const click_config_t *config)
{
    // Refuse settings that make no sense. A delay of 0 is fine: click right away
    if (config->sample_rate_hz <= 0 || config->delay_sec < 0.0f) {
        return NULL;
    }

    // Allocate the click
    click_t *click = calloc(1, sizeof(*click));
    if (click == NULL)
        return NULL;

    // Turn the times into samples
    click->sample_rate_hz = config->sample_rate_hz;
    click->delay_samples = config->delay_sec * config->sample_rate_hz;
    click->sound_samples = (int)(CLICK_LENGTH_SEC * click->sample_rate_hz);

    // Nothing planned and nothing playing. Not the 0 from calloc, which would start a click now
    click->wait = -1;
    click->pos = -1;

    // Allocate the sound. If that fails, free the click too, because nobody else can
    click->sound = calloc((size_t)click->sound_samples, sizeof(*click->sound));
    if (click->sound == NULL) {
        free(click);
        return NULL;
    }

    // Work out the sound now, so that playing it only has to read the array
    click_make_sound(click);

    return click;
}

void click_destroy(click_t *click)
{
    if (click == NULL)
        return;

    // The sound first, because the pointer to it is inside click
    free(click->sound);
    free(click);
}

void click_set_enabled(click_t *click, bool enabled) { click->enabled = enabled; }

void click_set_level(click_t *click, float level) { click->level = dsp_clamp(level, 0.0f, 1.0f); }

void click_beat(click_t *click, float phase, float bpm)
{
    // There is no beat length without a tempo, and this would divide by 0
    if (bpm <= 0) {
        return;
    }

    // phase is in beats, and one beat lasts 60 / bpm seconds
    float samples_since_beat = phase * 60.0f / bpm * click->sample_rate_hz;

    // The click comes delay_samples after the beat, and part of that has already passed. Wait for
    // what is left, so that the clicks stay even however late we hear about each beat:
    //
    //   beat          now                   click
    //    |-------------|----------------------|
    //     already past          wait
    //    |<---------- delay_samples --------->|
    float wait = click->delay_samples - samples_since_beat;

    // Below 0 the click is already late, so start it now: a negative wait would mean that none is
    // planned. The upper limit is for a phase just below 0
    click->wait = (int)dsp_clamp(wait, 0.0f, click->delay_samples);
}

void click_process(click_t *click, const float *in, float *out, int num_samples)
{
    for (int n = 0; n < num_samples; n++) {
        // Once for every sample, also when silent, because it keeps the countdown going
        float next_click = click_next_sample(click);

        // Loud playing and a click together can go past full scale
        out[n] = dsp_clamp(in[n] + next_click, -1.0f, 1.0f);
    }
}
