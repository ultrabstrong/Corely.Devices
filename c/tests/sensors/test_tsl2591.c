#include <stddef.h>
#include <stdint.h>

#include "corely/host/i2c.h"
#include "corely/host/os.h"
#include "corely/port/os.h"
#include "corely/status.h"
#include "corely/tsl2591.h"
#include "unity.h"

#define STEPS_MAX 32U
#define GAIN_LOW 0x00U
#define GAIN_MEDIUM 0x10U

static corely_host_i2c_step_t steps[STEPS_MAX];
static uint8_t writes[STEPS_MAX][2];
static uint8_t reads[STEPS_MAX][4];
static size_t used;

static void add(size_t write_length, size_t read_length, corely_status_t result)
{
    corely_host_i2c_step_t made = {
        CORELY_TSL2591_ADDRESS, writes[used], write_length, reads[used], read_length, result};
    steps[used] = made;
    used++;
}

static void wrote(uint8_t command, uint8_t value)
{
    writes[used][0] = command;
    writes[used][1] = value;
    add(2U, 0U, CORELY_OK);
}

static void read_byte(uint8_t command, uint8_t value, corely_status_t result)
{
    writes[used][0] = command;
    reads[used][0] = value;
    add(1U, 1U, result);
}

static void read_channels(uint16_t full, uint16_t infrared)
{
    writes[used][0] = 0xB4U;
    reads[used][0] = (uint8_t)(full & 0xFFU);
    reads[used][1] = (uint8_t)(full >> 8U);
    reads[used][2] = (uint8_t)(infrared & 0xFFU);
    reads[used][3] = (uint8_t)(infrared >> 8U);
    add(1U, 4U, CORELY_OK);
}

static void measured_at(uint8_t gain, uint16_t full, uint16_t infrared)
{
    wrote(0xA1U, gain);
    wrote(0xA0U, 0x03U);
    read_byte(0xB3U, 0x01U, CORELY_OK);
    read_channels(full, infrared);
    wrote(0xA0U, 0x00U);
}

static void measured(uint16_t full, uint16_t infrared)
{
    measured_at(GAIN_MEDIUM, full, infrared);
}

static void play(void)
{
    corely_host_i2c_script(steps, used);
}

static void played_all(void)
{
    TEST_ASSERT_EQUAL_size_t(0U, corely_host_i2c_remaining());
    TEST_ASSERT_FALSE(corely_host_i2c_mismatched());
}

void setUp(void)
{
    used = 0U;
    corely_host_os_reset(0U);
    corely_host_i2c_script(NULL, 0U);
}

void tearDown(void)
{
}

static void test_open_checks_the_id_and_powers_off(void)
{
    read_byte(0xB2U, 0x50U, CORELY_OK);
    wrote(0xA0U, 0x00U);
    play();

    TEST_ASSERT_EQUAL(CORELY_OK, corely_tsl2591_open());
    played_all();
}

static void test_open_is_not_found_for_another_device_and_passes_on_a_bus_failure(void)
{
    read_byte(0xB2U, 0x51U, CORELY_OK);
    read_byte(0xB2U, 0x00U, CORELY_E_TIMEOUT);
    play();

    TEST_ASSERT_EQUAL(CORELY_E_NOT_FOUND, corely_tsl2591_open());
    TEST_ASSERT_EQUAL(CORELY_E_TIMEOUT, corely_tsl2591_open());
    played_all();
}

static void test_fluorescent_light_takes_the_first_segment(void)
{
    corely_tsl2591_reading_t reading;

    measured(6000U, 1000U);
    play();

    TEST_ASSERT_EQUAL(CORELY_OK, corely_tsl2591_read(&reading));
    played_all();
    TEST_ASSERT_EQUAL_UINT32(711552U, reading.millilux);
    TEST_ASSERT_EQUAL_UINT16(6000U, reading.full);
    TEST_ASSERT_EQUAL_UINT16(1000U, reading.infrared);
    TEST_ASSERT_EQUAL_UINT32(105U, corely_now_ms());
}

static void test_dimmed_incandescent_light_takes_the_second_segment(void)
{
    corely_tsl2591_reading_t reading;

    measured(6000U, 3200U);
    play();

    TEST_ASSERT_EQUAL(CORELY_OK, corely_tsl2591_read(&reading));
    TEST_ASSERT_EQUAL_UINT32(128602U, reading.millilux);
}

static void test_mostly_infrared_light_reads_zero(void)
{
    corely_tsl2591_reading_t reading;

    measured(100U, 90U);
    play();

    TEST_ASSERT_EQUAL(CORELY_OK, corely_tsl2591_read(&reading));
    TEST_ASSERT_EQUAL_UINT32(0U, reading.millilux);
}

static void test_the_gain_falls_near_saturation_and_rises_again_after(void)
{
    corely_tsl2591_reading_t reading;

    measured(32999U, 9000U);
    measured(33000U, 9000U);
    measured_at(GAIN_LOW, 1320U, 360U);
    measured(1000U, 100U);
    play();

    TEST_ASSERT_EQUAL(CORELY_OK, corely_tsl2591_read(&reading));
    TEST_ASSERT_FALSE(reading.low_gain);
    TEST_ASSERT_EQUAL_UINT32(2976605U, reading.millilux);
    TEST_ASSERT_EQUAL(CORELY_OK, corely_tsl2591_read(&reading));
    TEST_ASSERT_TRUE(reading.low_gain);
    TEST_ASSERT_FALSE(reading.saturated);
    TEST_ASSERT_EQUAL_UINT32(2976768U, reading.millilux);
    TEST_ASSERT_EQUAL(CORELY_OK, corely_tsl2591_read(&reading));
    TEST_ASSERT_FALSE(reading.low_gain);
    played_all();
}

static void test_a_sunny_window_is_read_whichever_channel_fills_first(void)
{
    corely_tsl2591_reading_t reading;

    measured(36863U, 36863U);
    measured_at(GAIN_LOW, 12000U, 5000U);
    measured(30000U, 36863U);
    measured_at(GAIN_LOW, 4000U, 2000U);
    play();

    TEST_ASSERT_EQUAL(CORELY_OK, corely_tsl2591_read(&reading));
    TEST_ASSERT_EQUAL_UINT32(15504000U, reading.millilux);
    TEST_ASSERT_EQUAL(CORELY_OK, corely_tsl2591_read(&reading));
    TEST_ASSERT_EQUAL_UINT32(2937600U, reading.millilux);
    played_all();
}

static void test_light_past_the_range_reads_as_its_top(void)
{
    corely_tsl2591_reading_t reading;

    measured(36863U, 9000U);
    measured_at(GAIN_LOW, 36863U, 9000U);
    measured(36863U, 0U);
    measured_at(GAIN_LOW, 30000U, 0U);
    play();

    for (uint32_t i = 0U; i < 2U; i++)
    {
        TEST_ASSERT_EQUAL(CORELY_OK, corely_tsl2591_read(&reading));
        TEST_ASSERT_TRUE(reading.saturated);
        TEST_ASSERT_EQUAL_UINT32(CORELY_TSL2591_MILLILUX_MAX, reading.millilux);
    }
    played_all();
}

static void test_infrared_above_full_is_a_fault(void)
{
    corely_tsl2591_reading_t reading;

    measured(1000U, 1001U);
    play();

    TEST_ASSERT_EQUAL(CORELY_E_IO, corely_tsl2591_read(&reading));
    played_all();
}

static void test_a_count_of_noise_in_the_dark_is_dark_not_a_fault(void)
{
    corely_tsl2591_reading_t reading;

    measured(0U, 1U);
    play();

    TEST_ASSERT_EQUAL(CORELY_OK, corely_tsl2591_read(&reading));
    TEST_ASSERT_EQUAL_UINT32(0U, reading.millilux);
    TEST_ASSERT_FALSE(reading.saturated);
    played_all();
}

static void test_waits_for_valid_data_then_times_out(void)
{
    corely_tsl2591_reading_t reading;

    wrote(0xA1U, GAIN_MEDIUM);
    wrote(0xA0U, 0x03U);
    for (uint32_t i = 0U; i < 5U; i++)
    {
        read_byte(0xB3U, 0x00U, CORELY_OK);
    }
    wrote(0xA0U, 0x00U);
    play();

    TEST_ASSERT_EQUAL(CORELY_E_TIMEOUT, corely_tsl2591_read(&reading));
    played_all();
    TEST_ASSERT_EQUAL_UINT32(125U, corely_now_ms());
}

static void test_a_bus_failure_still_powers_the_sensor_off(void)
{
    corely_tsl2591_reading_t reading;

    wrote(0xA1U, GAIN_MEDIUM);
    wrote(0xA0U, 0x03U);
    read_byte(0xB3U, 0x00U, CORELY_E_IO);
    wrote(0xA0U, 0x00U);
    play();

    TEST_ASSERT_EQUAL(CORELY_E_IO, corely_tsl2591_read(&reading));
    played_all();
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_tsl2591_read(NULL));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_open_checks_the_id_and_powers_off);
    RUN_TEST(test_open_is_not_found_for_another_device_and_passes_on_a_bus_failure);
    RUN_TEST(test_fluorescent_light_takes_the_first_segment);
    RUN_TEST(test_dimmed_incandescent_light_takes_the_second_segment);
    RUN_TEST(test_mostly_infrared_light_reads_zero);
    RUN_TEST(test_the_gain_falls_near_saturation_and_rises_again_after);
    RUN_TEST(test_a_sunny_window_is_read_whichever_channel_fills_first);
    RUN_TEST(test_light_past_the_range_reads_as_its_top);
    RUN_TEST(test_infrared_above_full_is_a_fault);
    RUN_TEST(test_a_count_of_noise_in_the_dark_is_dark_not_a_fault);
    RUN_TEST(test_waits_for_valid_data_then_times_out);
    RUN_TEST(test_a_bus_failure_still_powers_the_sensor_off);
    return UNITY_END();
}
