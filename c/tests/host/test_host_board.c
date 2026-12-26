#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "corely/host/device.h"
#include "corely/host/gpio.h"
#include "corely/host/i2c.h"
#include "corely/host/os.h"
#include "corely/host/power.h"
#include "corely/host/rand.h"
#include "corely/host/watchdog.h"
#include "corely/port/device.h"
#include "corely/port/gpio.h"
#include "corely/port/i2c.h"
#include "corely/port/power.h"
#include "corely/port/rand.h"
#include "corely/port/watchdog.h"
#include "corely/status.h"
#include "unity.h"

static unsigned edges;
static bool edge_high;
static uint8_t edge_pin;

static void hear(void *context, uint8_t pin, bool high)
{
    (void)context;
    edges++;
    edge_pin = pin;
    edge_high = high;
}

void setUp(void)
{
    corely_host_os_reset(0U);
    corely_host_device_reset();
    corely_host_gpio_reset();
    corely_host_power_reset();
    corely_host_rand_reset(1U);
    corely_host_watchdog_reset();
    edges = 0U;
}

void tearDown(void)
{
}

static void test_random_bytes_differ_and_repeat_only_for_the_same_seed(void)
{
    uint8_t first[32];
    uint8_t second[32];

    TEST_ASSERT_EQUAL(CORELY_OK, corely_rand_fill(first, sizeof(first)));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_rand_fill(second, sizeof(second)));
    TEST_ASSERT_NOT_EQUAL(0, memcmp(first, second, sizeof(first)));
    corely_host_rand_reset(1U);
    TEST_ASSERT_EQUAL(CORELY_OK, corely_rand_fill(second, sizeof(second)));
    TEST_ASSERT_EQUAL_MEMORY(first, second, sizeof(first));
    corely_host_rand_fail(true);
    TEST_ASSERT_EQUAL(CORELY_E_IO, corely_rand_fill(second, sizeof(second)));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_rand_fill(NULL, 1U));
}

static void test_a_device_is_what_it_was_made_as(void)
{
    const uint8_t mac[CORELY_DEVICE_MAC_BYTES] = {1U, 2U, 3U, 4U, 5U, 6U};
    uint8_t seed[CORELY_DEVICE_SEED_BYTES];
    uint8_t out[CORELY_DEVICE_SEED_BYTES];

    memset(seed, 9, sizeof(seed));
    TEST_ASSERT_EQUAL(CORELY_E_NOT_FOUND, corely_device_seed(out));
    TEST_ASSERT_EQUAL(CORELY_E_NOT_FOUND, corely_device_factory(out, 1U));
    corely_host_device_set_mac(mac);
    corely_host_device_set_seed(seed);
    corely_host_device_set_factory(mac, sizeof(mac));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_device_seed(out));
    TEST_ASSERT_EQUAL_MEMORY(seed, out, sizeof(seed));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_device_mac(out));
    TEST_ASSERT_EQUAL_MEMORY(mac, out, sizeof(mac));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_device_factory(out, sizeof(mac)));
    TEST_ASSERT_EQUAL(CORELY_E_TOO_LARGE, corely_device_factory(out, sizeof(mac) + 1U));
    TEST_ASSERT_EQUAL_STRING("host", corely_device_chip());
    corely_host_device_set_heap_low(40960U);
    TEST_ASSERT_EQUAL_UINT32(40960U, corely_device_heap_low());
}

static void test_a_sleep_and_the_wake_after_it(void)
{
    const corely_sleep_t sleep = {5000U, 0x0AU};

    TEST_ASSERT_EQUAL(CORELY_RESET_POWER_ON, corely_power_reset());
    TEST_ASSERT_FALSE(corely_host_power_dozing());
    TEST_ASSERT_EQUAL(CORELY_OK, corely_power_doze(true));
    TEST_ASSERT_TRUE(corely_host_power_dozing());
    corely_power_sleep(&sleep);
    TEST_ASSERT_FALSE(corely_host_power_dozing());
    TEST_ASSERT_EQUAL(CORELY_HOST_POWER_ASLEEP, corely_host_power_state());
    TEST_ASSERT_EQUAL_UINT32(5000U, corely_host_power_sleep()->duration_ms);
    corely_host_power_wake(0x08U);
    TEST_ASSERT_EQUAL(CORELY_HOST_POWER_RUNNING, corely_host_power_state());
    TEST_ASSERT_EQUAL(CORELY_RESET_DEEP_SLEEP, corely_power_reset());
    TEST_ASSERT_EQUAL_UINT32(0x08U, corely_power_woken_by());
    corely_host_power_wake(0x02U);
    TEST_ASSERT_EQUAL_UINT32(0x08U, corely_power_woken_by());
}

static void test_a_restart_keeps_its_reason_cut_to_what_fits(void)
{
    char reason[80];

    memset(reason, 'x', sizeof(reason) - 1U);
    reason[sizeof(reason) - 1U] = '\0';
    corely_power_restart("update");
    TEST_ASSERT_EQUAL(CORELY_HOST_POWER_RESTARTED, corely_host_power_state());
    corely_host_power_boot();
    TEST_ASSERT_EQUAL(CORELY_HOST_POWER_RUNNING, corely_host_power_state());
    TEST_ASSERT_EQUAL(CORELY_RESET_RESTART, corely_power_reset());
    TEST_ASSERT_EQUAL_STRING("update", corely_power_reason());
    corely_host_power_crash(CORELY_RESET_PANIC, reason);
    TEST_ASSERT_EQUAL(CORELY_RESET_PANIC, corely_power_reset());
    TEST_ASSERT_EQUAL_size_t(CORELY_POWER_REASON_MAX, strlen(corely_power_reason()));
}

static void test_a_crash_is_left_until_it_is_forgotten(void)
{
    const corely_crash_t crash = {"link", 0x42000010U, {0x42000100U, 0x42000200U}, 2U};
    corely_crash_t found;

    TEST_ASSERT_FALSE(corely_power_crash(&found));
    corely_host_power_leave_crash(&crash);
    TEST_ASSERT_TRUE(corely_power_crash(&found));
    TEST_ASSERT_EQUAL_STRING("link", found.task);
    TEST_ASSERT_EQUAL_UINT8(2U, found.frame_count);
    corely_power_forget_crash();
    TEST_ASSERT_FALSE(corely_power_crash(&found));
}

static void test_the_bus_is_let_go_until_it_is_used(void)
{
    const uint8_t byte = 1U;
    const corely_i2c_transfer_t transfer = {.address = 0x44U, .write = &byte, .write_length = 1U};

    corely_host_i2c_script(NULL, 0U);
    TEST_ASSERT_FALSE(corely_host_i2c_released());
    corely_i2c_release();
    TEST_ASSERT_TRUE(corely_host_i2c_released());
    TEST_ASSERT_EQUAL(CORELY_E_IO, corely_i2c_transfer(&transfer));
    TEST_ASSERT_FALSE(corely_host_i2c_released());
}

static void test_usb_comes_and_goes(void)
{
    TEST_ASSERT_FALSE(corely_power_usb());
    corely_host_power_set_usb(true);
    TEST_ASSERT_TRUE(corely_power_usb());
}

static void test_an_input_reads_its_pull_and_tells_of_each_edge(void)
{
    const corely_gpio_input_t input = {3U, CORELY_PULL_UP, hear, NULL};

    TEST_ASSERT_EQUAL(CORELY_OK, corely_gpio_input(&input));
    TEST_ASSERT_TRUE(corely_gpio_read(3U));
    corely_host_gpio_drive(3U, true);
    TEST_ASSERT_EQUAL_UINT(0U, edges);
    corely_host_gpio_drive(3U, false);
    TEST_ASSERT_EQUAL_UINT(1U, edges);
    TEST_ASSERT_EQUAL_UINT8(3U, edge_pin);
    TEST_ASSERT_FALSE(edge_high);
    TEST_ASSERT_EQUAL(CORELY_OK, corely_gpio_input(&input));
    TEST_ASSERT_FALSE(corely_gpio_read(3U));
    TEST_ASSERT_FALSE(corely_gpio_read(CORELY_HOST_GPIO_PINS));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_gpio_input(NULL));
}

static void test_an_output_is_written_only_as_an_output(void)
{
    corely_gpio_write(5U, true);
    TEST_ASSERT_FALSE(corely_host_gpio_level(5U));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_gpio_output(5U, false));
    corely_gpio_write(5U, true);
    TEST_ASSERT_TRUE(corely_host_gpio_level(5U));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_gpio_output(CORELY_HOST_GPIO_PINS, true));
}

static void test_a_duty_and_a_voltage(void)
{
    uint32_t millivolts = 0U;

    TEST_ASSERT_EQUAL(CORELY_OK, corely_gpio_pwm(6U, 1234U));
    TEST_ASSERT_EQUAL_UINT16(1234U, corely_host_gpio_duty(6U));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_gpio_pwm(CORELY_HOST_GPIO_PINS, 1U));
    corely_host_gpio_set_millivolts(0U, 1960U);
    TEST_ASSERT_EQUAL(CORELY_OK, corely_gpio_millivolts(0U, &millivolts));
    TEST_ASSERT_EQUAL_UINT32(1960U, millivolts);
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_gpio_millivolts(0U, NULL));
}

static void test_the_watchdog_runs_out_unless_it_is_fed(void)
{
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_watchdog_start(0U));
    TEST_ASSERT_FALSE(corely_host_watchdog_expired());
    TEST_ASSERT_EQUAL(CORELY_OK, corely_watchdog_start(8000U));
    TEST_ASSERT_EQUAL(CORELY_E_STATE, corely_watchdog_start(8000U));
    TEST_ASSERT_TRUE(corely_host_watchdog_started());
    TEST_ASSERT_EQUAL(CORELY_OK, corely_host_os_advance(7999U));
    corely_watchdog_feed();
    TEST_ASSERT_EQUAL(CORELY_OK, corely_host_os_advance(7999U));
    TEST_ASSERT_FALSE(corely_host_watchdog_expired());
    TEST_ASSERT_EQUAL(CORELY_OK, corely_host_os_advance(1U));
    corely_watchdog_feed();
    TEST_ASSERT_TRUE(corely_host_watchdog_expired());
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_random_bytes_differ_and_repeat_only_for_the_same_seed);
    RUN_TEST(test_a_device_is_what_it_was_made_as);
    RUN_TEST(test_a_sleep_and_the_wake_after_it);
    RUN_TEST(test_a_restart_keeps_its_reason_cut_to_what_fits);
    RUN_TEST(test_a_crash_is_left_until_it_is_forgotten);
    RUN_TEST(test_the_bus_is_let_go_until_it_is_used);
    RUN_TEST(test_usb_comes_and_goes);
    RUN_TEST(test_an_input_reads_its_pull_and_tells_of_each_edge);
    RUN_TEST(test_an_output_is_written_only_as_an_output);
    RUN_TEST(test_a_duty_and_a_voltage);
    RUN_TEST(test_the_watchdog_runs_out_unless_it_is_fed);
    return UNITY_END();
}
