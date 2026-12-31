/*

Unit tests for denoise.c, through the public functions only. They run on a computer, not the
board. From esp32/:

  make ut_denoise

*/

#include "denoise.h"
#include "denoise_priv.h"
#include "unity.h"
#include <math.h>
#include <string.h>

#define SAMPLE_RATE_HZ 41667
#define COUNT          SAMPLE_RATE_HZ // one second
#define HALF           (COUNT / 2)
#define NOTE_HZ        330.0
#define TWO_PI_D       6.28318530717959

static const denoise_config_t config = {.sample_rate_hz = SAMPLE_RATE_HZ};

static denoise_t *denoise;
static float in[COUNT];
static float out[COUNT];

// Unity runs this before each test, so every test starts with a new denoise
void setUp(void)
{
    denoise = denoise_create(&config);
    TEST_ASSERT_NOT_NULL(denoise);
    memset(in, 0, sizeof(in));
    memset(out, 0, sizeof(out));
}

void tearDown(void) { denoise_destroy(denoise); }

// Fills in[from] up to in[to] with a note
static void fill_note(int from, int to, float level)
{
    for (int i = from; i < to; i++) {
        in[i] = level * (float)sin(TWO_PI_D * NOTE_HZ * i / SAMPLE_RATE_HZ);
    }
}

// The loudest of samples[from] up to samples[to]
static float peak(const float *samples, int from, int to)
{
    float loudest = 0.0f;
    for (int i = from; i < to; i++) {
        loudest = fmaxf(loudest, fabsf(samples[i]));
    }
    return loudest;
}

static void test_bad_config_refused(void)
{
    const denoise_config_t zero = {.sample_rate_hz = 0};
    const denoise_config_t too_low = {.sample_rate_hz = (int)(2.0f * TREBLE_CUT_HZ)};
    TEST_ASSERT_NULL(denoise_create(&zero));
    TEST_ASSERT_NULL(denoise_create(&too_low));
}

static void test_destroy_null(void) { denoise_destroy(NULL); }

static void test_silence_stays_silent(void)
{
    denoise_process(denoise, in, out, COUNT);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, peak(out, 0, COUNT));
}

// A loud note keeps its level
static void test_note_passes(void)
{
    fill_note(0, COUNT, 0.5f);
    denoise_process(denoise, in, out, COUNT);
    TEST_ASSERT_FLOAT_WITHIN(0.005f, 0.5f, peak(out, HALF, COUNT));
}

// A quiet note, still above the opening level
static void test_soft_note_passes(void)
{
    float level = 2.0f * GATE_OPEN_LEVEL;
    fill_note(0, COUNT, level);
    denoise_process(denoise, in, out, COUNT);
    TEST_ASSERT_FLOAT_WITHIN(0.02f * level, level, peak(out, HALF, COUNT));
}

// Sound that starts below the opening level is never heard
static void test_quiet_noise_is_muted(void)
{
    fill_note(0, COUNT, 0.5f * GATE_OPEN_LEVEL);
    denoise_process(denoise, in, out, COUNT);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, peak(out, 0, COUNT));
}

// A loud note opens the gate. The high tone on top of it must almost disappear
static void test_treble_is_cut(void)
{
    static float note_only[COUNT];
    fill_note(0, COUNT, 0.5f);
    denoise_process(denoise, in, note_only, COUNT);

    denoise_t *second = denoise_create(&config);
    TEST_ASSERT_NOT_NULL(second);
    for (int i = 0; i < COUNT; i++) {
        in[i] += 0.5f * (float)sin(TWO_PI_D * 3.0 * (double)TREBLE_CUT_HZ * i / SAMPLE_RATE_HZ);
    }
    denoise_process(second, in, out, COUNT);
    denoise_destroy(second);

    for (int i = 0; i < COUNT; i++) {
        out[i] -= note_only[i];
    }
    TEST_ASSERT_LESS_THAN_FLOAT(0.5f * 0.003f, peak(out, HALF, COUNT)); // over 50 dB less
}

// After a note, the gate fades the hiss out and does not switch it off at once
static void test_fades_out_after_a_note(void)
{
    float hiss = 0.25f * GATE_OPEN_LEVEL;
    fill_note(0, HALF, 0.1f);
    fill_note(HALF, COUNT, hiss);
    denoise_process(denoise, in, out, COUNT);

    int early = HALF + SAMPLE_RATE_HZ / 20; // 0.05 s
    TEST_ASSERT_GREATER_THAN_FLOAT(0.9f * hiss, peak(out, early, early + 500));
    TEST_ASSERT_LESS_THAN_FLOAT(0.5f * hiss, peak(out, COUNT - 500, COUNT));
}

// The first part of a note is not lost
static void test_opens_fast(void)
{
    fill_note(HALF, COUNT, 0.5f);
    denoise_process(denoise, in, out, COUNT);
    int after = HALF + SAMPLE_RATE_HZ / 100; // 10 ms
    TEST_ASSERT_GREATER_THAN_FLOAT(0.48f, peak(out, after, after + 200));
}

// Between the two levels, the gate stays as it was
static void test_does_not_flutter(void)
{
    float between = 0.5f * (GATE_OPEN_LEVEL + GATE_CLOSE_LEVEL);
    fill_note(0, COUNT, 1.05f * between);
    denoise_process(denoise, in, out, COUNT);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, peak(out, 0, COUNT));

    fill_note(0, 2000, 0.1f); // now open it first
    fill_note(2000, COUNT, 1.15f * between);
    denoise_process(denoise, in, out, COUNT);
    TEST_ASSERT_GREATER_THAN_FLOAT(between, peak(out, COUNT - 500, COUNT));
}

static void test_block_size_and_in_place(void)
{
    static float whole[COUNT];
    fill_note(0, HALF, 0.3f);
    denoise_process(denoise, in, whole, COUNT);

    denoise_t *second = denoise_create(&config);
    TEST_ASSERT_NOT_NULL(second);
    for (int i = 0; i < COUNT; i += 128) {
        denoise_process(second, &in[i], &in[i], COUNT - i < 128 ? COUNT - i : 128);
    }
    denoise_destroy(second);
    TEST_ASSERT_EQUAL_MEMORY(whole, in, sizeof(in));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_bad_config_refused);
    RUN_TEST(test_destroy_null);
    RUN_TEST(test_silence_stays_silent);
    RUN_TEST(test_note_passes);
    RUN_TEST(test_soft_note_passes);
    RUN_TEST(test_quiet_noise_is_muted);
    RUN_TEST(test_treble_is_cut);
    RUN_TEST(test_fades_out_after_a_note);
    RUN_TEST(test_opens_fast);
    RUN_TEST(test_does_not_flutter);
    RUN_TEST(test_block_size_and_in_place);
    return UNITY_END();
}
