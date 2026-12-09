#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "corely/host/i2c.h"
#include "corely/host/os.h"
#include "corely/port/os.h"
#include "corely/sensirion.h"
#include "corely/status.h"
#include "unity.h"

#define SHT 0x44U
#define SGP 0x59U
#define WORD_BYTES 3U

static uint8_t replies[4][9];
static uint8_t commands[4][8];
static corely_host_i2c_step_t steps[4];

static uint8_t crc8(uint8_t high, uint8_t low)
{
    uint8_t crc = 0xFFU;
    uint8_t bytes[2] = {high, low};

    for (size_t i = 0U; i < 2U; i++)
    {
        crc ^= bytes[i];
        for (uint8_t bit = 0U; bit < 8U; bit++)
        {
            uint32_t shifted = (uint32_t)crc << 1U;
            crc = (uint8_t)(((crc & 0x80U) != 0U) ? (shifted ^ 0x31U) : shifted);
        }
    }
    return crc;
}

static void put_word(uint8_t *out, uint16_t value)
{
    out[0] = (uint8_t)(value >> 8U);
    out[1] = (uint8_t)value;
    out[2] = crc8(out[0], out[1]);
}

static void step(size_t index, uint8_t address, size_t write_length, size_t read_length,
                 corely_status_t result)
{
    corely_host_i2c_step_t made = {address,        commands[index], write_length,
                                   replies[index], read_length,     result};
    steps[index] = made;
}

static void command(size_t index, uint16_t code, size_t bytes)
{
    if (bytes == 1U)
    {
        commands[index][0] = (uint8_t)code;
        return;
    }
    commands[index][0] = (uint8_t)(code >> 8U);
    commands[index][1] = (uint8_t)code;
}

void setUp(void)
{
    memset(replies, 0, sizeof(replies));
    memset(commands, 0, sizeof(commands));
    memset(steps, 0, sizeof(steps));
    corely_host_os_reset(0U);
    corely_host_i2c_script(NULL, 0U);
}

void tearDown(void)
{
}

static void script_sht40(uint16_t temperature_ticks, uint16_t humidity_ticks)
{
    command(0U, 0xFDU, 1U);
    step(0U, SHT, 1U, 0U, CORELY_OK);
    put_word(&replies[1][0], temperature_ticks);
    put_word(&replies[1][WORD_BYTES], humidity_ticks);
    step(1U, SHT, 0U, 6U, CORELY_OK);
    corely_host_i2c_script(steps, 2U);
}

static void test_sht40_reads_with_the_high_precision_command_and_converts(void)
{
    corely_climate_t climate = {0, 0};

    script_sht40(0x6666U, 0x8000U);

    TEST_ASSERT_EQUAL(CORELY_OK, corely_sht40_read(&climate));
    TEST_ASSERT_EQUAL_INT32(24998, climate.temperature_mc);
    TEST_ASSERT_EQUAL_INT32(56500, climate.humidity_mpct);
    TEST_ASSERT_EQUAL_UINT32(10U, corely_now_ms());
    TEST_ASSERT_EQUAL_size_t(0U, corely_host_i2c_remaining());
    TEST_ASSERT_FALSE(corely_host_i2c_mismatched());
}

static void test_sht40_crops_humidity_to_the_range_the_datasheet_gives(void)
{
    corely_climate_t climate = {0, 0};

    script_sht40(0x6666U, 0xFFFFU);
    TEST_ASSERT_EQUAL(CORELY_OK, corely_sht40_read(&climate));
    TEST_ASSERT_EQUAL_INT32(100000, climate.humidity_mpct);

    script_sht40(0x6666U, 0x0000U);
    TEST_ASSERT_EQUAL(CORELY_OK, corely_sht40_read(&climate));
    TEST_ASSERT_EQUAL_INT32(0, climate.humidity_mpct);
}

static void test_sht40_refuses_a_reply_whose_crc_is_wrong_and_keeps_the_last_reading(void)
{
    corely_climate_t climate = {1, 2};

    script_sht40(0x6666U, 0x8000U);
    replies[1][2] ^= 0x01U;

    TEST_ASSERT_EQUAL(CORELY_E_IO, corely_sht40_read(&climate));
    TEST_ASSERT_EQUAL_INT32(1, climate.temperature_mc);
    TEST_ASSERT_EQUAL_INT32(2, climate.humidity_mpct);
}

static void test_sht40_passes_on_the_ports_status_for_a_bus_failure(void)
{
    corely_climate_t climate = {0, 0};

    command(0U, 0xFDU, 1U);
    step(0U, SHT, 1U, 0U, CORELY_E_TIMEOUT);
    corely_host_i2c_script(steps, 1U);

    TEST_ASSERT_EQUAL(CORELY_E_TIMEOUT, corely_sht40_read(&climate));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_sht40_read(NULL));
}

static void test_sht40_serial_reads_two_words(void)
{
    uint32_t serial = 0U;

    command(0U, 0x89U, 1U);
    step(0U, SHT, 1U, 0U, CORELY_OK);
    put_word(&replies[1][0], 0x1234U);
    put_word(&replies[1][WORD_BYTES], 0x5678U);
    step(1U, SHT, 0U, 6U, CORELY_OK);
    corely_host_i2c_script(steps, 2U);

    TEST_ASSERT_EQUAL(CORELY_OK, corely_sht40_serial(&serial));
    TEST_ASSERT_EQUAL_HEX32(0x12345678U, serial);
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_sht40_serial(NULL));
}

static void script_gas(uint16_t code, uint16_t humidity, uint16_t temperature, size_t words)
{
    command(0U, code, 2U);
    put_word(&commands[0][2], humidity);
    put_word(&commands[0][2U + WORD_BYTES], temperature);
    step(0U, SGP, 8U, 0U, CORELY_OK);
    step(1U, SGP, 0U, words * WORD_BYTES, CORELY_OK);
    corely_host_i2c_script(steps, 2U);
}

static void test_sgp41_measures_with_compensation_ticks_from_the_climate(void)
{
    corely_climate_t climate = {-10000, 80000};
    corely_gas_raw_t raw = {0U, 0U};

    script_gas(0x2619U, 52428U, 13107U, 2U);
    put_word(&replies[1][0], 30000U);
    put_word(&replies[1][WORD_BYTES], 15000U);

    TEST_ASSERT_EQUAL(CORELY_OK, corely_sgp41_measure(&climate, &raw));
    TEST_ASSERT_EQUAL_UINT16(30000U, raw.voc);
    TEST_ASSERT_EQUAL_UINT16(15000U, raw.nox);
    TEST_ASSERT_EQUAL_UINT32(50U, corely_now_ms());
    TEST_ASSERT_EQUAL_size_t(0U, corely_host_i2c_remaining());
}

static void test_sgp41_without_a_climate_compensates_for_25_degrees_and_half_humidity(void)
{
    corely_gas_raw_t raw = {0U, 0U};

    script_gas(0x2619U, 32767U, 26214U, 2U);
    put_word(&replies[1][0], 1U);
    put_word(&replies[1][WORD_BYTES], 2U);

    TEST_ASSERT_EQUAL(CORELY_OK, corely_sgp41_measure(NULL, &raw));
    TEST_ASSERT_FALSE(corely_host_i2c_mismatched());
}

static void test_sgp41_clamps_a_climate_outside_the_compensation_range(void)
{
    corely_climate_t climate = {200000, 150000};
    corely_gas_raw_t raw = {0U, 0U};

    script_gas(0x2619U, 65535U, 65535U, 2U);
    put_word(&replies[1][0], 1U);
    put_word(&replies[1][WORD_BYTES], 2U);
    TEST_ASSERT_EQUAL(CORELY_OK, corely_sgp41_measure(&climate, &raw));

    climate.temperature_mc = -60000;
    climate.humidity_mpct = -5;
    script_gas(0x2619U, 0U, 0U, 2U);
    put_word(&replies[1][0], 1U);
    put_word(&replies[1][WORD_BYTES], 2U);
    TEST_ASSERT_EQUAL(CORELY_OK, corely_sgp41_measure(&climate, &raw));
    TEST_ASSERT_FALSE(corely_host_i2c_mismatched());
}

static void test_sgp41_refuses_a_raw_signal_that_is_no_measurement(void)
{
    corely_gas_raw_t raw = {0U, 0U};

    script_gas(0x2619U, 32767U, 26214U, 2U);
    put_word(&replies[1][0], 0xFFFFU);
    put_word(&replies[1][WORD_BYTES], 2U);
    TEST_ASSERT_EQUAL(CORELY_E_IO, corely_sgp41_measure(NULL, &raw));

    script_gas(0x2619U, 32767U, 26214U, 2U);
    put_word(&replies[1][0], 5U);
    put_word(&replies[1][WORD_BYTES], 0U);
    TEST_ASSERT_EQUAL(CORELY_E_IO, corely_sgp41_measure(NULL, &raw));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_sgp41_measure(NULL, NULL));
}

static void test_sgp41_conditions_and_returns_the_voc_signal(void)
{
    uint16_t voc = 0U;

    script_gas(0x2612U, 32767U, 26214U, 1U);
    put_word(&replies[1][0], 27000U);

    TEST_ASSERT_EQUAL(CORELY_OK, corely_sgp41_condition(NULL, &voc));
    TEST_ASSERT_EQUAL_UINT16(27000U, voc);
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_sgp41_condition(NULL, NULL));
}

static void script_heater_off_and_serial(void)
{
    command(0U, 0x3615U, 2U);
    step(0U, SGP, 2U, 0U, CORELY_OK);
    command(1U, 0x3682U, 2U);
    step(1U, SGP, 2U, 0U, CORELY_OK);
    put_word(&replies[2][0], 0x0001U);
    put_word(&replies[2][WORD_BYTES], 0x0203U);
    put_word(&replies[2][2U * WORD_BYTES], 0x0405U);
    step(2U, SGP, 0U, 9U, CORELY_OK);
    corely_host_i2c_script(steps, 3U);
}

static void test_sgp41_turns_its_heater_off_and_reads_its_serial(void)
{
    uint16_t serial[CORELY_SGP_SERIAL_WORDS] = {0U, 0U, 0U};

    script_heater_off_and_serial();

    TEST_ASSERT_EQUAL(CORELY_OK, corely_sgp41_heater_off());
    TEST_ASSERT_EQUAL(CORELY_OK, corely_sgp41_serial(serial));
    TEST_ASSERT_EQUAL_HEX16(0x0001U, serial[0]);
    TEST_ASSERT_EQUAL_HEX16(0x0405U, serial[2]);
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_sgp41_serial(NULL));
}

static void test_sgp40_measures_its_voc_signal(void)
{
    uint16_t voc = 0U;

    script_gas(0x260FU, 32767U, 26214U, 1U);
    put_word(&replies[1][0], 31000U);

    TEST_ASSERT_EQUAL(CORELY_OK, corely_sgp40_measure(NULL, &voc));
    TEST_ASSERT_EQUAL_UINT16(31000U, voc);
    TEST_ASSERT_EQUAL_UINT32(30U, corely_now_ms());

    script_gas(0x260FU, 32767U, 26214U, 1U);
    put_word(&replies[1][0], 0U);
    TEST_ASSERT_EQUAL(CORELY_E_IO, corely_sgp40_measure(NULL, &voc));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_sgp40_measure(NULL, NULL));
}

static void test_sgp40_turns_its_heater_off_and_reads_its_serial(void)
{
    uint16_t serial[CORELY_SGP_SERIAL_WORDS] = {0U, 0U, 0U};

    script_heater_off_and_serial();

    TEST_ASSERT_EQUAL(CORELY_OK, corely_sgp40_heater_off());
    TEST_ASSERT_EQUAL(CORELY_OK, corely_sgp40_serial(serial));
    TEST_ASSERT_EQUAL_HEX16(0x0203U, serial[1]);
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_sgp40_serial(NULL));
}

static void test_a_transfer_off_the_script_is_a_mismatch(void)
{
    corely_climate_t climate = {0, 0};

    command(0U, 0xF6U, 1U);
    step(0U, SHT, 1U, 0U, CORELY_OK);
    corely_host_i2c_script(steps, 1U);

    TEST_ASSERT_EQUAL(CORELY_E_IO, corely_sht40_read(&climate));
    TEST_ASSERT_TRUE(corely_host_i2c_mismatched());
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_sht40_reads_with_the_high_precision_command_and_converts);
    RUN_TEST(test_sht40_crops_humidity_to_the_range_the_datasheet_gives);
    RUN_TEST(test_sht40_refuses_a_reply_whose_crc_is_wrong_and_keeps_the_last_reading);
    RUN_TEST(test_sht40_passes_on_the_ports_status_for_a_bus_failure);
    RUN_TEST(test_sht40_serial_reads_two_words);
    RUN_TEST(test_sgp41_measures_with_compensation_ticks_from_the_climate);
    RUN_TEST(test_sgp41_without_a_climate_compensates_for_25_degrees_and_half_humidity);
    RUN_TEST(test_sgp41_clamps_a_climate_outside_the_compensation_range);
    RUN_TEST(test_sgp41_refuses_a_raw_signal_that_is_no_measurement);
    RUN_TEST(test_sgp41_conditions_and_returns_the_voc_signal);
    RUN_TEST(test_sgp41_turns_its_heater_off_and_reads_its_serial);
    RUN_TEST(test_sgp40_measures_its_voc_signal);
    RUN_TEST(test_sgp40_turns_its_heater_off_and_reads_its_serial);
    RUN_TEST(test_a_transfer_off_the_script_is_a_mismatch);
    return UNITY_END();
}
