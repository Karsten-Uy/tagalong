/*

Unit tests for output.c, through the public functions only. They run on a computer, not the
board. From esp32/:

  make ut_output

*/

#include "output.h"
#include "output_priv.h"
#include "unity.h"
#include <math.h>

#define SAMPLE_RATE_HZ 41667
#define COUNT          (SAMPLE_RATE_HZ / 2) // long enough for every fade to end
#define LAST           (COUNT - 1)

static const output_config_t config = {.sample_rate_hz = SAMPLE_RATE_HZ};

static output_t *output;
static float guitar[COUNT];
static float click[COUNT];
static float left[COUNT];
static float right[COUNT];

// Unity runs this before each test, so every test starts with a new output
void setUp(void)
{
    output = output_create(&config);
    TEST_ASSERT_NOT_NULL(output);
}

void tearDown(void) { output_destroy(output); }

// Runs the output on a steady guitar and click
static void run(float guitar_level, float click_level)
{
    for (int i = 0; i < COUNT; i++) {
        guitar[i] = guitar_level;
        click[i] = click_level;
    }
    output_process(output, guitar, click, left, right, COUNT);
}

// The biggest change from one sample to the next
static float biggest_step(const float *samples)
{
    float biggest = 0.0f;
    for (int i = 1; i < COUNT; i++) {
        biggest = fmaxf(biggest, fabsf(samples[i] - samples[i - 1]));
    }
    return biggest;
}

static void test_bad_config_refused(void)
{
    const output_config_t zero = {.sample_rate_hz = 0};
    TEST_ASSERT_NULL(output_create(&zero));
    output_destroy(NULL); // must not crash
}

// Split is the mode at the start, and neither sound may leak into the other side
static void test_split(void)
{
    run(0.3f, 0.2f);
    for (int i = 0; i < COUNT; i++) {
        TEST_ASSERT_EQUAL_FLOAT(0.3f, left[i]);
        TEST_ASSERT_EQUAL_FLOAT(0.2f, right[i]);
    }
}

static void test_mixed_and_back(void)
{
    output_set_mixed(output, true);
    run(0.3f, 0.2f);
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, 0.5f, left[LAST]);
    TEST_ASSERT_EQUAL_FLOAT(0.2f, right[LAST]); // still only the click

    output_set_mixed(output, false);
    run(0.3f, 0.2f);
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, 0.3f, left[LAST]);
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, 0.2f, right[LAST]);
}

// In both modes the gain changes the guitar and the click by the same amount
static void test_gain_is_for_both_sounds(void)
{
    output_set_gain(output, 0.5f);
    run(0.4f, 0.1f);
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, 0.2f, left[LAST]);
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, 0.05f, right[LAST]);

    output_set_mixed(output, true);
    run(0.4f, 0.1f);
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, 0.25f, left[LAST]);
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, 0.05f, right[LAST]);
}

static void test_negative_gain_is_silent(void)
{
    output_set_gain(output, -1.0f);
    run(0.4f, 0.0f);
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, 0.0f, left[LAST]);
}

// A sudden jump would be heard as a click
static void test_changes_fade(void)
{
    output_set_gain(output, 2.0f);
    output_set_mixed(output, true);
    run(0.3f, 0.05f);
    TEST_ASSERT_LESS_THAN_FLOAT(0.002f, biggest_step(left));
    TEST_ASSERT_LESS_THAN_FLOAT(0.002f, biggest_step(right));
}

// Unchanged up to the knee. Above it, louder in is still louder out, on both sides of zero, and
// never past 1
static void test_limiter(void)
{
    float last = 0.0f;
    for (int i = 1; i <= 30; i++) {
        float level = 0.05f * (float)i;
        run(level, -level);
        if (level <= LIMIT_KNEE)
            TEST_ASSERT_FLOAT_WITHIN(1e-6f, level, left[LAST]);
        TEST_ASSERT_TRUE(left[LAST] > last);
        TEST_ASSERT_TRUE(left[LAST] < 1.0f);
        TEST_ASSERT_EQUAL_FLOAT(-left[LAST], right[LAST]);
        last = left[LAST];
    }

    // The loudest that can happen: everything at full scale, boosted and mixed
    output_set_gain(output, 2.0f);
    output_set_mixed(output, true);
    run(1.0f, 1.0f);
    TEST_ASSERT_TRUE(left[LAST] <= 1.0f);
    TEST_ASSERT_TRUE(right[LAST] <= 1.0f);
}

static void test_in_place(void)
{
    output_set_mixed(output, true);
    run(0.3f, 0.2f); // let the fade end
    output_process(output, guitar, click, guitar, click, COUNT);
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, 0.5f, guitar[LAST]);
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, 0.2f, click[LAST]);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_bad_config_refused);
    RUN_TEST(test_split);
    RUN_TEST(test_mixed_and_back);
    RUN_TEST(test_gain_is_for_both_sounds);
    RUN_TEST(test_negative_gain_is_silent);
    RUN_TEST(test_changes_fade);
    RUN_TEST(test_limiter);
    RUN_TEST(test_in_place);
    return UNITY_END();
}
