#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "corely/light.h"
#include "corely/status.h"
#include "unity.h"

#define FULL CORELY_LIGHT_DUTY_MAX

static const corely_light_step_t double_blink[] = {
    {150U, true}, {150U, false}, {150U, true}, {9550U, false}};

static const corely_light_pattern_t pairing = {
    CORELY_LIGHT_PULSE, {0U, 0U, 255U}, 2000U, 180U, NULL, 0U, 1U};
static const corely_light_pattern_t rising = {
    CORELY_LIGHT_PULSE, {255U, 0U, 0U}, 2000U, 0U, NULL, 0U, 1U};
static const corely_light_pattern_t success = {
    CORELY_LIGHT_STEADY, {0U, 255U, 0U}, 0U, 0U, NULL, 0U, 2U};
static const corely_light_pattern_t needs_pairing = {
    CORELY_LIGHT_SEQUENCE, {255U, 0U, 0U}, 0U, 0U, double_blink, 4U, 3U};
static const corely_light_pattern_t alert = {
    CORELY_LIGHT_BLINK, {255U, 0U, 0U}, 150U, 0U, NULL, 0U, 4U};
static const corely_light_pattern_t red = {
    CORELY_LIGHT_STEADY, {255U, 0U, 0U}, 0U, 0U, NULL, 0U, 9U};

static corely_light_t light;
static corely_light_output_t output;

static corely_light_config_t plain(void)
{
    corely_light_config_t config = {
        {CORELY_LIGHT_ONE, CORELY_LIGHT_ONE, CORELY_LIGHT_ONE}, CORELY_LIGHT_ONE, false};
    return config;
}

static bool show(const corely_light_pattern_t *pattern, uint32_t now, uint32_t duration, bool force)
{
    corely_light_request_t request = {pattern, duration, force};
    return corely_light_show(&light, &request, now);
}

static void expect(uint32_t now, uint16_t red_duty, uint16_t green_duty, uint16_t blue_duty)
{
    corely_light_output(&light, now, &output);
    TEST_ASSERT_EQUAL_UINT16(red_duty, output.duty[0]);
    TEST_ASSERT_EQUAL_UINT16(green_duty, output.duty[1]);
    TEST_ASSERT_EQUAL_UINT16(blue_duty, output.duty[2]);
}

void setUp(void)
{
    corely_light_config_t config = plain();

    memset(&output, 0, sizeof(output));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_light_init(&light, &config));
}

void tearDown(void)
{
}

static void test_light_is_dark_and_idle_until_shown(void)
{
    expect(0U, 0U, 0U, 0U);
    TEST_ASSERT_NULL(corely_light_current(&light));
    TEST_ASSERT_EQUAL_UINT32(CORELY_LIGHT_IDLE, corely_light_wait_ms(&light, 0U));
}

static void test_light_steady_shows_its_colour_and_stays_idle(void)
{
    TEST_ASSERT_TRUE(show(&success, 100U, 0U, false));

    expect(100U, 0U, FULL, 0U);
    expect(900000U, 0U, FULL, 0U);
    TEST_ASSERT_EQUAL_PTR(&success, corely_light_current(&light));
    TEST_ASSERT_EQUAL_UINT32(CORELY_LIGHT_IDLE, corely_light_wait_ms(&light, 100U));
}

static void test_light_scales_each_channel_and_the_brightness(void)
{
    corely_light_config_t config = {{CORELY_LIGHT_ONE, 13107U, CORELY_LIGHT_ONE}, 32768U, false};
    corely_light_pattern_t white = success;

    white.colour.red = 255U;
    white.colour.blue = 255U;
    TEST_ASSERT_EQUAL(CORELY_OK, corely_light_init(&light, &config));
    TEST_ASSERT_TRUE(show(&white, 0U, 0U, false));

    expect(0U, 32767U, 6553U, 32767U);
}

static void test_light_active_low_inverts_every_duty(void)
{
    corely_light_config_t config = plain();

    config.active_low = true;
    TEST_ASSERT_EQUAL(CORELY_OK, corely_light_init(&light, &config));
    expect(0U, FULL, FULL, FULL);
    TEST_ASSERT_TRUE(show(&success, 0U, 0U, false));
    expect(0U, FULL, 0U, FULL);
}

static void test_light_blink_is_lit_for_one_interval_then_dark_for_one(void)
{
    TEST_ASSERT_TRUE(show(&alert, 1000U, 0U, false));

    expect(1000U, FULL, 0U, 0U);
    TEST_ASSERT_EQUAL_UINT32(150U, corely_light_wait_ms(&light, 1000U));
    expect(1149U, FULL, 0U, 0U);
    TEST_ASSERT_EQUAL_UINT32(1U, corely_light_wait_ms(&light, 1149U));
    expect(1150U, 0U, 0U, 0U);
    expect(1299U, 0U, 0U, 0U);
    expect(1300U, FULL, 0U, 0U);
}

static void test_light_pulse_follows_the_sine_from_its_start_degrees(void)
{
    TEST_ASSERT_TRUE(show(&pairing, 0U, 0U, false));
    expect(0U, 0U, 0U, FULL);
    expect(39U, 0U, 0U, FULL);
    TEST_ASSERT_EQUAL_UINT32(1U, corely_light_wait_ms(&light, 39U));
    expect(40U, 0U, 0U, 65277U);
    expect(1000U, 0U, 0U, 0U);

    TEST_ASSERT_TRUE(show(&rising, 0U, 0U, true));
    expect(0U, 0U, 0U, 0U);
    expect(40U, 257U, 0U, 0U);
    expect(480U, 30709U, 0U, 0U);
    expect(520U, 34825U, 0U, 0U);
    expect(1000U, FULL, 0U, 0U);
    expect(1960U, 257U, 0U, 0U);
    expect(2000U, 0U, 0U, 0U);
}

static void test_light_pulse_shorter_than_its_steps_moves_a_step_each_millisecond(void)
{
    corely_light_pattern_t quick = rising;

    quick.period_ms = 10U;
    TEST_ASSERT_TRUE(show(&quick, 0U, 0U, false));

    TEST_ASSERT_EQUAL_UINT32(1U, corely_light_wait_ms(&light, 0U));
    expect(25U, FULL, 0U, 0U);
}

static void test_light_sequence_walks_its_steps_and_repeats(void)
{
    TEST_ASSERT_TRUE(show(&needs_pairing, 0U, 0U, false));

    expect(0U, FULL, 0U, 0U);
    TEST_ASSERT_EQUAL_UINT32(150U, corely_light_wait_ms(&light, 0U));
    expect(150U, 0U, 0U, 0U);
    expect(300U, FULL, 0U, 0U);
    expect(450U, 0U, 0U, 0U);
    TEST_ASSERT_EQUAL_UINT32(9550U, corely_light_wait_ms(&light, 450U));
    expect(9999U, 0U, 0U, 0U);
    expect(10000U, FULL, 0U, 0U);
}

static void test_light_a_lower_rank_number_wins_unless_forced(void)
{
    TEST_ASSERT_TRUE(show(&pairing, 0U, 0U, false));

    TEST_ASSERT_FALSE(show(&alert, 10U, 0U, false));
    TEST_ASSERT_EQUAL_PTR(&pairing, corely_light_current(&light));
    TEST_ASSERT_TRUE(show(&alert, 10U, 0U, true));
    TEST_ASSERT_EQUAL_PTR(&alert, corely_light_current(&light));
    TEST_ASSERT_TRUE(show(&success, 20U, 0U, false));
    TEST_ASSERT_EQUAL_PTR(&success, corely_light_current(&light));
}

static void test_light_showing_the_same_pattern_again_restarts_it(void)
{
    TEST_ASSERT_TRUE(show(&alert, 0U, 0U, false));
    expect(150U, 0U, 0U, 0U);

    TEST_ASSERT_TRUE(show(&alert, 150U, 0U, false));

    expect(150U, FULL, 0U, 0U);
}

static void test_light_flash_goes_dark_after_its_duration(void)
{
    TEST_ASSERT_TRUE(show(&success, 0U, 5000U, false));

    TEST_ASSERT_EQUAL_UINT32(5000U, corely_light_wait_ms(&light, 0U));
    expect(4999U, 0U, FULL, 0U);
    TEST_ASSERT_EQUAL_UINT32(0U, corely_light_wait_ms(&light, 6000U));
    expect(5000U, 0U, 0U, 0U);
    TEST_ASSERT_NULL(corely_light_current(&light));
}

static void test_light_flash_wait_is_the_sooner_of_its_end_and_the_next_step(void)
{
    TEST_ASSERT_TRUE(show(&alert, 0U, 200U, false));

    TEST_ASSERT_EQUAL_UINT32(150U, corely_light_wait_ms(&light, 0U));
    TEST_ASSERT_EQUAL_UINT32(20U, corely_light_wait_ms(&light, 180U));
}

static void test_light_a_new_show_cancels_a_flash(void)
{
    TEST_ASSERT_TRUE(show(&success, 0U, 100U, false));
    TEST_ASSERT_TRUE(show(&success, 50U, 0U, false));

    expect(1000U, 0U, FULL, 0U);
}

static void test_light_end_turns_off_only_the_pattern_showing(void)
{
    TEST_ASSERT_TRUE(show(&success, 0U, 0U, false));

    corely_light_end(&light, &alert);
    TEST_ASSERT_EQUAL_PTR(&success, corely_light_current(&light));
    corely_light_end(&light, &success);
    TEST_ASSERT_NULL(corely_light_current(&light));
    TEST_ASSERT_TRUE(show(&red, 0U, 0U, false));
    corely_light_off(&light);
    expect(0U, 0U, 0U, 0U);
}

static void test_light_pattern_check_refuses_patterns_it_cannot_play(void)
{
    corely_light_pattern_t pattern = alert;
    static const corely_light_step_t huge[] = {{UINT32_MAX, true}, {1U, false}};
    static const corely_light_step_t empty[] = {{0U, true}};

    TEST_ASSERT_EQUAL(CORELY_OK, corely_light_pattern_check(&pattern));
    pattern.period_ms = 0U;
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_light_pattern_check(&pattern));
    pattern = rising;
    pattern.period_ms = 0U;
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_light_pattern_check(&pattern));
    pattern = needs_pairing;
    pattern.steps = NULL;
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_light_pattern_check(&pattern));
    pattern = needs_pairing;
    pattern.step_count = 0U;
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_light_pattern_check(&pattern));
    pattern.steps = huge;
    pattern.step_count = 2U;
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_light_pattern_check(&pattern));
    pattern.steps = empty;
    pattern.step_count = 1U;
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_light_pattern_check(&pattern));
    pattern = success;
    pattern.kind = (corely_light_kind_t)99;
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_light_pattern_check(&pattern));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_light_pattern_check(NULL));
    TEST_ASSERT_FALSE(show(&pattern, 0U, 0U, true));
}

static void test_light_init_refuses_scales_above_one(void)
{
    corely_light_config_t config = plain();

    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_light_init(NULL, &config));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_light_init(&light, NULL));
    config.brightness = CORELY_LIGHT_ONE + 1U;
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_light_init(&light, &config));
    config = plain();
    config.channel_scale[2] = CORELY_LIGHT_ONE + 1U;
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_light_init(&light, &config));
}

static void test_light_functions_ignore_missing_parts(void)
{
    corely_light_request_t request = {&success, 0U, false};

    TEST_ASSERT_FALSE(corely_light_show(NULL, &request, 0U));
    TEST_ASSERT_FALSE(corely_light_show(&light, NULL, 0U));
    corely_light_off(NULL);
    corely_light_end(NULL, &success);
    corely_light_end(&light, NULL);
    corely_light_output(NULL, 0U, &output);
    corely_light_output(&light, 0U, NULL);
    TEST_ASSERT_NULL(corely_light_current(NULL));
    TEST_ASSERT_EQUAL_UINT32(CORELY_LIGHT_IDLE, corely_light_wait_ms(NULL, 0U));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_light_is_dark_and_idle_until_shown);
    RUN_TEST(test_light_steady_shows_its_colour_and_stays_idle);
    RUN_TEST(test_light_scales_each_channel_and_the_brightness);
    RUN_TEST(test_light_active_low_inverts_every_duty);
    RUN_TEST(test_light_blink_is_lit_for_one_interval_then_dark_for_one);
    RUN_TEST(test_light_pulse_follows_the_sine_from_its_start_degrees);
    RUN_TEST(test_light_pulse_shorter_than_its_steps_moves_a_step_each_millisecond);
    RUN_TEST(test_light_sequence_walks_its_steps_and_repeats);
    RUN_TEST(test_light_a_lower_rank_number_wins_unless_forced);
    RUN_TEST(test_light_showing_the_same_pattern_again_restarts_it);
    RUN_TEST(test_light_flash_goes_dark_after_its_duration);
    RUN_TEST(test_light_flash_wait_is_the_sooner_of_its_end_and_the_next_step);
    RUN_TEST(test_light_a_new_show_cancels_a_flash);
    RUN_TEST(test_light_end_turns_off_only_the_pattern_showing);
    RUN_TEST(test_light_pattern_check_refuses_patterns_it_cannot_play);
    RUN_TEST(test_light_init_refuses_scales_above_one);
    RUN_TEST(test_light_functions_ignore_missing_parts);
    return UNITY_END();
}
