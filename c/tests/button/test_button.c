#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "corely/button.h"
#include "corely/status.h"
#include "unity.h"

#define DEBOUNCE 50U
#define START 1000U

static corely_button_t button;
static corely_button_event_t event;

static corely_button_config_t holds(uint8_t count)
{
    corely_button_config_t config = {DEBOUNCE, {3000U, 10000U, 20000U, 30000U}, count};
    return config;
}

static void start(uint8_t count, bool pressed)
{
    corely_button_config_t config = holds(count);

    TEST_ASSERT_EQUAL(CORELY_OK, corely_button_init(&button, &config, START, pressed));
}

static void expect(uint32_t now, corely_button_kind_t kind, uint8_t hold)
{
    TEST_ASSERT_TRUE(corely_button_next(&button, now, &event));
    TEST_ASSERT_EQUAL(kind, event.kind);
    TEST_ASSERT_EQUAL_UINT8(hold, event.hold);
}

static void expect_none(uint32_t now)
{
    TEST_ASSERT_FALSE(corely_button_next(&button, now, &event));
}

void setUp(void)
{
    memset(&button, 0, sizeof(button));
    memset(&event, 0, sizeof(event));
}

void tearDown(void)
{
}

static void test_button_without_holds_presses_once_the_press_settles(void)
{
    start(0U, false);

    corely_button_input(&button, 2000U, true);
    expect_none(2049U);
    expect(2050U, CORELY_BUTTON_PRESS, 0U);
    expect_none(2051U);
    corely_button_input(&button, 2200U, false);
    expect(2250U, CORELY_BUTTON_RELEASE, 0U);
    expect_none(2300U);
}

static void test_button_ignores_a_glitch_shorter_than_the_debounce(void)
{
    start(0U, false);

    corely_button_input(&button, 2000U, true);
    corely_button_input(&button, 2030U, false);

    expect_none(3000U);
    TEST_ASSERT_EQUAL_UINT32(CORELY_BUTTON_IDLE, corely_button_wait_ms(&button, 3000U));
}

static void test_button_with_holds_presses_on_release_after_the_release_event(void)
{
    start(2U, false);

    corely_button_input(&button, 2000U, true);
    expect_none(2050U);
    corely_button_input(&button, 2500U, false);
    expect(2550U, CORELY_BUTTON_RELEASE, 0U);
    expect(2550U, CORELY_BUTTON_PRESS, 0U);
    expect_none(2551U);
}

static void test_button_hold_fires_at_each_threshold_from_the_edge_and_never_presses(void)
{
    start(2U, false);

    corely_button_input(&button, 2000U, true);
    expect_none(2050U);
    expect_none(4999U);
    expect(5000U, CORELY_BUTTON_HOLD, 0U);
    expect_none(11999U);
    expect(12000U, CORELY_BUTTON_HOLD, 1U);
    expect_none(40000U);
    corely_button_input(&button, 40000U, false);
    expect(40050U, CORELY_BUTTON_RELEASE, 0U);
    expect_none(40051U);
}

static void test_button_a_late_look_gives_every_hold_passed_in_order(void)
{
    start(2U, false);

    corely_button_input(&button, 2000U, true);

    expect(13000U, CORELY_BUTTON_HOLD, 0U);
    expect(13000U, CORELY_BUTTON_HOLD, 1U);
    expect_none(13000U);
}

static void test_button_bouncing_while_held_does_not_restart_the_hold(void)
{
    start(1U, false);

    corely_button_input(&button, 2000U, true);
    expect_none(2050U);
    corely_button_input(&button, 4000U, false);
    corely_button_input(&button, 4020U, true);

    expect(5000U, CORELY_BUTTON_HOLD, 0U);
}

static void test_button_held_at_start_gives_nothing_until_a_new_press(void)
{
    start(1U, true);

    expect_none(9000U);
    corely_button_input(&button, 9000U, false);
    expect_none(9050U);
    expect_none(9100U);
    corely_button_input(&button, 9100U, true);
    expect_none(9150U);
    corely_button_input(&button, 9200U, false);
    expect(9250U, CORELY_BUTTON_RELEASE, 0U);
    expect(9250U, CORELY_BUTTON_PRESS, 0U);
}

static void test_button_wait_ms_says_when_to_look_next(void)
{
    start(2U, false);

    TEST_ASSERT_EQUAL_UINT32(CORELY_BUTTON_IDLE, corely_button_wait_ms(&button, 2000U));
    corely_button_input(&button, 2000U, true);
    TEST_ASSERT_EQUAL_UINT32(40U, corely_button_wait_ms(&button, 2010U));
    TEST_ASSERT_EQUAL_UINT32(0U, corely_button_wait_ms(&button, 2100U));
    expect_none(2100U);
    TEST_ASSERT_EQUAL_UINT32(2900U, corely_button_wait_ms(&button, 2100U));
    corely_button_input(&button, 2200U, false);
    TEST_ASSERT_EQUAL_UINT32(30U, corely_button_wait_ms(&button, 2220U));
    expect(2250U, CORELY_BUTTON_RELEASE, 0U);
    TEST_ASSERT_EQUAL_UINT32(0U, corely_button_wait_ms(&button, 2250U));
    expect(2250U, CORELY_BUTTON_PRESS, 0U);
    TEST_ASSERT_EQUAL_UINT32(CORELY_BUTTON_IDLE, corely_button_wait_ms(&button, 2250U));
    TEST_ASSERT_EQUAL_UINT32(CORELY_BUTTON_IDLE, corely_button_wait_ms(NULL, 2250U));
}

static void test_button_works_across_the_clock_wrapping(void)
{
    corely_button_config_t config = holds(1U);

    TEST_ASSERT_EQUAL(CORELY_OK, corely_button_init(&button, &config, UINT32_MAX - 100U, false));
    corely_button_input(&button, UINT32_MAX - 10U, true);

    expect_none(39U);
    TEST_ASSERT_EQUAL_UINT32(2950U, corely_button_wait_ms(&button, 39U));
    expect(2989U, CORELY_BUTTON_HOLD, 0U);
}

static void test_button_init_refuses_holds_out_of_order_or_too_many(void)
{
    corely_button_config_t config = holds(2U);

    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_button_init(NULL, &config, START, false));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_button_init(&button, NULL, START, false));
    config.hold_count = CORELY_BUTTON_HOLDS_MAX + 1U;
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_button_init(&button, &config, START, false));
    config = holds(2U);
    config.holds_ms[1] = config.holds_ms[0];
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_button_init(&button, &config, START, false));
    config = holds(1U);
    config.holds_ms[0] = DEBOUNCE;
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_button_init(&button, &config, START, false));
    config = holds(CORELY_BUTTON_HOLDS_MAX);
    TEST_ASSERT_EQUAL(CORELY_OK, corely_button_init(&button, &config, START, false));
}

static void test_button_functions_ignore_missing_parts(void)
{
    start(0U, false);

    corely_button_input(NULL, 2000U, true);
    TEST_ASSERT_FALSE(corely_button_next(NULL, 2000U, &event));
    TEST_ASSERT_FALSE(corely_button_next(&button, 2000U, NULL));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_button_without_holds_presses_once_the_press_settles);
    RUN_TEST(test_button_ignores_a_glitch_shorter_than_the_debounce);
    RUN_TEST(test_button_with_holds_presses_on_release_after_the_release_event);
    RUN_TEST(test_button_hold_fires_at_each_threshold_from_the_edge_and_never_presses);
    RUN_TEST(test_button_a_late_look_gives_every_hold_passed_in_order);
    RUN_TEST(test_button_bouncing_while_held_does_not_restart_the_hold);
    RUN_TEST(test_button_held_at_start_gives_nothing_until_a_new_press);
    RUN_TEST(test_button_wait_ms_says_when_to_look_next);
    RUN_TEST(test_button_works_across_the_clock_wrapping);
    RUN_TEST(test_button_init_refuses_holds_out_of_order_or_too_many);
    RUN_TEST(test_button_functions_ignore_missing_parts);
    return UNITY_END();
}
