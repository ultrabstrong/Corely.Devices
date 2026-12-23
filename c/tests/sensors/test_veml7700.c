#include <stddef.h>
#include <stdint.h>

#include "corely/host/i2c.h"
#include "corely/host/os.h"
#include "corely/port/os.h"
#include "corely/status.h"
#include "corely/veml7700.h"
#include "unity.h"

#define STEPS_MAX 32U
#define GAIN_EIGHTH 0x1000U
#define GAIN_QUARTER 0x1800U
#define GAIN_ONE 0x0000U
#define GAIN_TWO 0x0800U
#define TIME_25 0x0300U
#define TIME_50 0x0200U
#define TIME_100 0x0000U
#define TIME_200 0x0040U
#define TIME_400 0x0080U
#define TIME_800 0x00C0U
#define SHUT_DOWN 0x0001U

static corely_host_i2c_step_t steps[STEPS_MAX];
static uint8_t writes[STEPS_MAX][3];
static uint8_t reads[STEPS_MAX][2];
static size_t used;

static void add(size_t write_length, size_t read_length, corely_status_t result)
{
    corely_host_i2c_step_t made = {
        CORELY_VEML7700_ADDRESS, writes[used], write_length, reads[used], read_length, result};
    steps[used] = made;
    used++;
}

static void write_word(uint8_t command, uint16_t value)
{
    writes[used][0] = command;
    writes[used][1] = (uint8_t)(value & 0xFFU);
    writes[used][2] = (uint8_t)(value >> 8U);
    add(3U, 0U, CORELY_OK);
}

static void read_word(uint8_t command, uint16_t value, corely_status_t result)
{
    writes[used][0] = command;
    reads[used][0] = (uint8_t)(value & 0xFFU);
    reads[used][1] = (uint8_t)(value >> 8U);
    add(1U, 2U, result);
}

static void measured(uint16_t settings, uint16_t counts)
{
    write_word(0x00U, (uint16_t)(settings | SHUT_DOWN));
    write_word(0x00U, settings);
    read_word(0x04U, counts, CORELY_OK);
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

static void test_open_checks_the_device_id_and_shuts_down_without_power_saving(void)
{
    read_word(0x07U, 0xC481U, CORELY_OK);
    write_word(0x00U, SHUT_DOWN);
    write_word(0x03U, 0x0000U);
    play();

    TEST_ASSERT_EQUAL(CORELY_OK, corely_veml7700_open());
    played_all();
}

static void test_open_is_not_found_for_another_device_and_passes_on_a_bus_failure(void)
{
    read_word(0x07U, 0xC482U, CORELY_OK);
    read_word(0x07U, 0x0000U, CORELY_E_TIMEOUT);
    play();

    TEST_ASSERT_EQUAL(CORELY_E_NOT_FOUND, corely_veml7700_open());
    TEST_ASSERT_EQUAL(CORELY_E_TIMEOUT, corely_veml7700_open());
    played_all();
}

static void test_moderate_light_raises_the_gain_and_matches_vishay_example(void)
{
    corely_light_reading_t reading = {0};

    measured(GAIN_EIGHTH | TIME_100, 100U);
    measured(GAIN_QUARTER | TIME_100, 5581U);
    write_word(0x00U, SHUT_DOWN);
    play();

    TEST_ASSERT_EQUAL(CORELY_OK, corely_veml7700_read(&reading));
    played_all();
    TEST_ASSERT_UINT32_WITHIN(2U, 1658349U, reading.millilux);
    TEST_ASSERT_EQUAL_UINT16(5581U, reading.counts);
    TEST_ASSERT_EQUAL_UINT8(2U, reading.gain_step);
    TEST_ASSERT_EQUAL_INT8(0, reading.time_step);
    TEST_ASSERT_EQUAL_UINT32(256U, corely_now_ms());
}

static void test_darkness_climbs_every_gain_and_is_read_well_within_a_second(void)
{
    corely_light_reading_t reading = {0};

    measured(GAIN_EIGHTH | TIME_100, 0U);
    measured(GAIN_QUARTER | TIME_100, 1U);
    measured(GAIN_ONE | TIME_100, 4U);
    measured(GAIN_TWO | TIME_100, 8U);
    measured(GAIN_TWO | TIME_200, 13U);
    write_word(0x00U, SHUT_DOWN);
    play();

    TEST_ASSERT_EQUAL(CORELY_OK, corely_veml7700_read(&reading));
    played_all();
    TEST_ASSERT_EQUAL_UINT32(218U, reading.millilux);
    TEST_ASSERT_EQUAL_INT8(1, reading.time_step);
    TEST_ASSERT_EQUAL_UINT32(765U, corely_now_ms());
}

static void test_a_reading_starts_from_what_worked_last_and_agrees_with_it(void)
{
    corely_light_reading_t reading = {.gain_step = 4U, .time_step = 1};

    measured(GAIN_TWO | TIME_200, 13U);
    write_word(0x00U, SHUT_DOWN);
    play();

    TEST_ASSERT_EQUAL(CORELY_OK, corely_veml7700_read(&reading));
    played_all();
    TEST_ASSERT_EQUAL_UINT32(218U, reading.millilux);
    TEST_ASSERT_EQUAL_UINT32(253U, corely_now_ms());
}

static void test_light_that_comes_on_starts_from_the_lowest_gain_again(void)
{
    corely_light_reading_t reading = {.gain_step = 4U, .time_step = 1};

    measured(GAIN_TWO | TIME_200, 65535U);
    measured(GAIN_EIGHTH | TIME_100, 100U);
    measured(GAIN_QUARTER | TIME_100, 5581U);
    write_word(0x00U, SHUT_DOWN);
    play();

    TEST_ASSERT_EQUAL(CORELY_OK, corely_veml7700_read(&reading));
    played_all();
    TEST_ASSERT_UINT32_WITHIN(2U, 1658349U, reading.millilux);
    TEST_ASSERT_FALSE(reading.saturated);
}

static void test_a_failed_reading_starts_from_the_lowest_gain_next_time(void)
{
    corely_light_reading_t reading = {.gain_step = 4U, .time_step = 1};

    corely_host_i2c_script(NULL, 0U);
    TEST_ASSERT_NOT_EQUAL(CORELY_OK, corely_veml7700_read(&reading));
    TEST_ASSERT_EQUAL_UINT8(0U, reading.gain_step);
}

static void test_bright_light_shortens_the_integration_time_and_is_corrected(void)
{
    corely_light_reading_t reading = {0};

    measured(GAIN_EIGHTH | TIME_100, 20000U);
    measured(GAIN_EIGHTH | TIME_50, 10500U);
    measured(GAIN_EIGHTH | TIME_25, 5300U);
    write_word(0x00U, SHUT_DOWN);
    play();

    TEST_ASSERT_EQUAL(CORELY_OK, corely_veml7700_read(&reading));
    played_all();
    TEST_ASSERT_UINT32_WITHIN(20U, 18249756U, reading.millilux);
    TEST_ASSERT_FALSE(reading.saturated);
    TEST_ASSERT_EQUAL_INT8(-2, reading.time_step);
}

static void test_light_past_the_range_reads_as_its_top(void)
{
    corely_light_reading_t reading = {0};

    measured(GAIN_EIGHTH | TIME_100, 0xFFFFU);
    measured(GAIN_EIGHTH | TIME_50, 0xFFFFU);
    measured(GAIN_EIGHTH | TIME_25, 30000U);
    write_word(0x00U, SHUT_DOWN);
    play();

    TEST_ASSERT_EQUAL(CORELY_OK, corely_veml7700_read(&reading));
    played_all();
    TEST_ASSERT_EQUAL_UINT32(CORELY_VEML7700_MILLILUX_MAX, reading.millilux);
    TEST_ASSERT_TRUE(reading.saturated);
}

static void test_a_saturated_sensor_reads_as_the_top_of_its_range(void)
{
    corely_light_reading_t reading = {0};

    measured(GAIN_EIGHTH | TIME_100, 0xFFFFU);
    measured(GAIN_EIGHTH | TIME_50, 0xFFFFU);
    measured(GAIN_EIGHTH | TIME_25, 0xFFFFU);
    write_word(0x00U, SHUT_DOWN);
    play();

    TEST_ASSERT_EQUAL(CORELY_OK, corely_veml7700_read(&reading));
    played_all();
    TEST_ASSERT_EQUAL_UINT32(CORELY_VEML7700_MILLILUX_MAX, reading.millilux);
    TEST_ASSERT_TRUE(reading.saturated);
}

static void test_a_bus_failure_still_shuts_the_sensor_down(void)
{
    corely_light_reading_t reading = {0};

    write_word(0x00U, GAIN_EIGHTH | TIME_100 | SHUT_DOWN);
    write_word(0x00U, GAIN_EIGHTH | TIME_100);
    read_word(0x04U, 0U, CORELY_E_IO);
    write_word(0x00U, SHUT_DOWN);
    play();

    TEST_ASSERT_EQUAL(CORELY_E_IO, corely_veml7700_read(&reading));
    played_all();
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_veml7700_read(NULL));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_open_checks_the_device_id_and_shuts_down_without_power_saving);
    RUN_TEST(test_open_is_not_found_for_another_device_and_passes_on_a_bus_failure);
    RUN_TEST(test_moderate_light_raises_the_gain_and_matches_vishay_example);
    RUN_TEST(test_darkness_climbs_every_gain_and_is_read_well_within_a_second);
    RUN_TEST(test_a_reading_starts_from_what_worked_last_and_agrees_with_it);
    RUN_TEST(test_light_that_comes_on_starts_from_the_lowest_gain_again);
    RUN_TEST(test_a_failed_reading_starts_from_the_lowest_gain_next_time);
    RUN_TEST(test_bright_light_shortens_the_integration_time_and_is_corrected);
    RUN_TEST(test_light_past_the_range_reads_as_its_top);
    RUN_TEST(test_a_saturated_sensor_reads_as_the_top_of_its_range);
    RUN_TEST(test_a_bus_failure_still_shuts_the_sensor_down);
    return UNITY_END();
}
