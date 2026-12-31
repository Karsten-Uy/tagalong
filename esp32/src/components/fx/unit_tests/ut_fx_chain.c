/*

Unit tests for fx_chain.c, through the public functions only. They run on a computer, not the
board. From esp32/:

  make ut_fx_chain

*/

#include "fx_chain.h"
#include "fx_priv.h"
#include "unity.h"
#include <math.h>

#define SAMPLE_RATE_HZ 41667
#define BLOCK          128
#define COUNT          (BLOCK * 1000) // about 3 s
#define CHANGE_AT      (BLOCK * 300)
#define FADE_SAMPLES   ((int)(CHAIN_FADE_SEC * SAMPLE_RATE_HZ))

// One delay and one tremolo, with different notes, so that the order can be heard
typedef struct {
    fx_delay_t *delay;
    fx_tremolo_t *tremolo;
} effects_t;

static effects_t effects;  // used by the chain
static effects_t separate; // called one by one, to compare with
static fx_chain_t *chain;
static float in[COUNT];
static float out[COUNT];
static float expected[COUNT];

static effects_t create_effects(void)
{
    const fx_delay_config_t delay_config = {.sample_rate_hz = SAMPLE_RATE_HZ,
                                            .tempo_min_bpm = 60.0f};
    const fx_tremolo_config_t tremolo_config = {.sample_rate_hz = SAMPLE_RATE_HZ};
    effects_t e = {fx_delay_create(&delay_config), fx_tremolo_create(&tremolo_config)};
    TEST_ASSERT_NOT_NULL(e.delay);
    TEST_ASSERT_NOT_NULL(e.tremolo);
    fx_delay_set_note(e.delay, FX_NOTE_DOTTED_EIGHTH);
    fx_delay_set_feedback(e.delay, 0.0f); // so that sound from before a change is soon gone
    fx_delay_set_enabled(e.delay, true);
    fx_tremolo_set_note(e.tremolo, FX_NOTE_EIGHTH);
    fx_tremolo_set_enabled(e.tremolo, true);
    return e;
}

static void destroy_effects(effects_t *e)
{
    fx_delay_destroy(e->delay);
    fx_tremolo_destroy(e->tremolo);
}

// Unity runs this before each test, so every test starts with new effects and a new chain
void setUp(void)
{
    effects = create_effects();
    separate = create_effects();
    const fx_chain_config_t config = {.sample_rate_hz = SAMPLE_RATE_HZ, .delay = effects.delay,
                                      .tremolo = effects.tremolo};
    chain = fx_chain_create(&config);
    TEST_ASSERT_NOT_NULL(chain);
    for (int i = 0; i < COUNT; i++) {
        in[i] = 0.5f * sinf(6.2831853f * 110.0f * (float)i / SAMPLE_RATE_HZ);
    }
}

void tearDown(void)
{
    fx_chain_destroy(chain);
    destroy_effects(&effects);
    destroy_effects(&separate);
}

// Runs the chain from one sample to another, block by block as on the board
static void run_chain(int from, int to)
{
    for (int i = from; i < to; i += BLOCK) {
        fx_chain_process(chain, in + i, out + i, BLOCK);
    }
}

// Fills expected by calling the effects one by one
static void run_separate(bool tremolo_first)
{
    for (int i = 0; i < COUNT; i += BLOCK) {
        if (tremolo_first) {
            fx_tremolo_process(separate.tremolo, in + i, expected + i, BLOCK);
            fx_delay_process(separate.delay, expected + i, expected + i, BLOCK);
        } else {
            fx_delay_process(separate.delay, in + i, expected + i, BLOCK);
            fx_tremolo_process(separate.tremolo, expected + i, expected + i, BLOCK);
        }
    }
}

static float biggest_difference(int from)
{
    float biggest = 0.0f;
    for (int i = from; i < COUNT; i++) {
        biggest = fmaxf(biggest, fabsf(out[i] - expected[i]));
    }
    return biggest;
}

static void test_bad_config_refused(void)
{
    fx_chain_config_t config = {.sample_rate_hz = 0, .delay = effects.delay,
                                .tremolo = effects.tremolo};
    TEST_ASSERT_NULL(fx_chain_create(&config));
    config.sample_rate_hz = SAMPLE_RATE_HZ;
    config.delay = NULL;
    TEST_ASSERT_NULL(fx_chain_create(&config));
    config.delay = effects.delay;
    config.tremolo = NULL;
    TEST_ASSERT_NULL(fx_chain_create(&config));
    fx_chain_destroy(NULL); // must not crash
}

static void test_delay_first_at_the_start(void)
{
    run_chain(0, COUNT);
    run_separate(false);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, biggest_difference(0));
}

// Once the sound from before the change is gone, it is as if it always had this order. It must also
// really be another sound than delay first
static void test_change_to_tremolo_first(void)
{
    run_chain(0, CHANGE_AT);
    fx_chain_set_tremolo_first(chain, true);
    run_chain(CHANGE_AT, COUNT);

    run_separate(true);
    TEST_ASSERT_LESS_THAN_FLOAT(1e-4f, biggest_difference(COUNT / 2 + SAMPLE_RATE_HZ / 2));
    destroy_effects(&separate);
    separate = create_effects();
    run_separate(false);
    TEST_ASSERT_GREATER_THAN_FLOAT(0.05f, biggest_difference(COUNT / 2 + SAMPLE_RATE_HZ / 2));
}

// The change happens in silence, soon after it was asked for, and nothing jumps. Not later either,
// when the delay repeats that moment
static void test_change_does_not_pop(void)
{
    run_chain(0, CHANGE_AT);
    fx_chain_set_tremolo_first(chain, true);
    run_chain(CHANGE_AT, COUNT);

    TEST_ASSERT_EQUAL_FLOAT(0.0f, out[CHANGE_AT + FADE_SAMPLES + 1]);
    float before = 0.0f;
    float after = 0.0f;
    for (int i = CHANGE_AT / 2; i < COUNT; i++) {
        float step = fabsf(out[i] - out[i - 1]);
        if (i < CHANGE_AT)
            before = fmaxf(before, step);
        else
            after = fmaxf(after, step);
    }
    TEST_ASSERT_LESS_THAN_FLOAT(1.5f * before, after);
}

// Changing back before the fade ended keeps the old order, and the volume comes back. The
// delay repeats the short dip once, so compare after that
static void test_change_of_mind(void)
{
    run_chain(0, CHANGE_AT);
    fx_chain_set_tremolo_first(chain, true);
    run_chain(CHANGE_AT, CHANGE_AT + BLOCK);
    fx_chain_set_tremolo_first(chain, false);
    run_chain(CHANGE_AT + BLOCK, COUNT);
    run_separate(false);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, biggest_difference(COUNT / 2 + SAMPLE_RATE_HZ / 2));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_bad_config_refused);
    RUN_TEST(test_delay_first_at_the_start);
    RUN_TEST(test_change_to_tremolo_first);
    RUN_TEST(test_change_does_not_pop);
    RUN_TEST(test_change_of_mind);
    return UNITY_END();
}
