#include "emulator_tests.h"

#include <stdbool.h>
#include <stdint.h>

#include "corely/emulator.h"
#include "corely/port/ble.h"
#include "corely/port/gpio.h"
#include "corely/port/wifi.h"
#include "corely/sensirion.h"
#include "corely/status.h"
#include "unity.h"

#define INPUT 2U
#define OUTPUT 6U
#define NO_PIN 22U

static uint32_t edges;
static bool last_edge;

static void on_edge(void *context, uint8_t pin, bool high)
{
    (void)context;
    TEST_ASSERT_EQUAL_UINT8(INPUT, pin);
    edges++;
    last_edge = high;
}

static void a_pin_rests_where_it_is_pulled_and_follows_what_drives_it(void)
{
    const corely_gpio_input_t input = {.pin = INPUT, .pull = CORELY_PULL_UP, .edge = on_edge};

    edges = 0U;
    TEST_ASSERT_EQUAL(CORELY_OK, corely_gpio_input(&input));
    TEST_ASSERT_TRUE(corely_gpio_read(INPUT));
    corely_emulator_pin(INPUT, false);
    TEST_ASSERT_FALSE(corely_gpio_read(INPUT));
    corely_emulator_pin(INPUT, false);
    TEST_ASSERT_EQUAL_UINT32(1U, edges);
    TEST_ASSERT_FALSE(last_edge);
    corely_emulator_pin(INPUT, true);
    TEST_ASSERT_EQUAL_UINT32(2U, edges);
    TEST_ASSERT_TRUE(last_edge);
}

static void an_output_keeps_what_is_written(void)
{
    TEST_ASSERT_EQUAL(CORELY_OK, corely_gpio_output(OUTPUT, true));
    TEST_ASSERT_TRUE(corely_gpio_read(OUTPUT));
    corely_gpio_write(OUTPUT, false);
    TEST_ASSERT_FALSE(corely_gpio_read(OUTPUT));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_gpio_pwm(OUTPUT, 1U));
    TEST_ASSERT_TRUE(corely_gpio_read(OUTPUT));
}

static void the_supply_reads_what_it_is_set_to(void)
{
    uint32_t millivolts = 0U;

    corely_emulator_millivolts(1234U);
    TEST_ASSERT_EQUAL(CORELY_OK, corely_gpio_millivolts(0U, &millivolts));
    TEST_ASSERT_EQUAL_UINT32(1234U, millivolts);
}

static void a_pin_the_chip_does_not_have_is_refused(void)
{
    const corely_gpio_input_t input = {.pin = NO_PIN};
    uint32_t millivolts = 0U;

    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_gpio_input(&input));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_gpio_output(NO_PIN, true));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_gpio_millivolts(NO_PIN, &millivolts));
    TEST_ASSERT_FALSE(corely_gpio_read(NO_PIN));
}

static void the_climate_sensor_answers_and_no_other_does(void)
{
    corely_climate_t climate = {0};
    uint16_t serial[CORELY_SGP_SERIAL_WORDS] = {0};

    TEST_ASSERT_EQUAL(CORELY_OK, corely_sht40_read(&climate));
    TEST_ASSERT_INT32_WITHIN(10, 25000, climate.temperature_mc);
    TEST_ASSERT_INT32_WITHIN(10, 56500, (int32_t)climate.humidity_mpct);
    TEST_ASSERT_EQUAL(CORELY_E_IO, corely_sgp41_serial(serial));
}

static void on_ble(void *context, const corely_ble_event_t *event)
{
    (void)context;
    (void)event;
}

static void bluetooth_starts_and_nobody_is_there(void)
{
    const corely_ble_config_t config = {.name = "test", .callback = on_ble};
    const uint8_t byte = 0U;

    TEST_ASSERT_EQUAL(CORELY_E_STATE, corely_ble_advertise(0U));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_ble_init(&config));
    TEST_ASSERT_EQUAL(CORELY_E_STATE, corely_ble_init(&config));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_ble_advertise(0U));
    TEST_ASSERT_EQUAL(CORELY_E_NO_LINK, corely_ble_indicate(&byte, 1U));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_ble_quiet());
}

static void the_radio_is_checked(void)
{
    corely_wifi_network_t networks[1];
    const corely_wifi_join_t join = {.ssid = "x", .ssid_length = 1U, .timeout_ms = 1U};
    int8_t rssi = 0;

    TEST_ASSERT_EQUAL(CORELY_E_STATE, corely_wifi_join(&join));
    TEST_ASSERT_EQUAL(CORELY_E_STATE, corely_wifi_scan(networks, 1U));
    TEST_ASSERT_EQUAL(CORELY_E_STATE, corely_wifi_leave());
    TEST_ASSERT_EQUAL(CORELY_E_NO_LINK, corely_wifi_rssi(&rssi));
}

void run_emulator_tests(void)
{
    RUN_TEST(a_pin_rests_where_it_is_pulled_and_follows_what_drives_it);
    RUN_TEST(an_output_keeps_what_is_written);
    RUN_TEST(the_supply_reads_what_it_is_set_to);
    RUN_TEST(a_pin_the_chip_does_not_have_is_refused);
    RUN_TEST(the_climate_sensor_answers_and_no_other_does);
    RUN_TEST(bluetooth_starts_and_nobody_is_there);
    RUN_TEST(the_radio_is_checked);
}
