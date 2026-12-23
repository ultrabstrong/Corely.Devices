#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "corely/bosch.h"
#include "corely/host/i2c.h"
#include "corely/host/os.h"
#include "corely/port/os.h"
#include "corely/status.h"
#include "unity.h"

#define BMP_INT_CONFIG 0x14U
#define BMP_INT_SOURCE 0x15U
#define BMP_INT_ENABLE 0x08U
#define BMP_CMD 0x7EU
#define SOFT_RESET 0xB6U
#define BME_CTRL_HUM 0xF2U
#define BME_CTRL_MEAS 0xF4U
#define DATASHEET_PRESSURE_PA 100653

static uint8_t registers[CORELY_HOST_I2C_REGISTERS];
static corely_bmp580_t bmp;
static corely_bme280_t bme;

static void put_le16(uint8_t reg, int32_t value)
{
    registers[reg] = (uint8_t)((uint32_t)value & 0xFFU);
    registers[reg + 1U] = (uint8_t)(((uint32_t)value >> 8U) & 0xFFU);
}

static void put_be20(uint8_t reg, uint32_t value)
{
    registers[reg] = (uint8_t)(value >> 12U);
    registers[reg + 1U] = (uint8_t)(value >> 4U);
    registers[reg + 2U] = (uint8_t)((value & 0x0FU) << 4U);
}

static void bmp580_registers(uint32_t temperature_raw, uint32_t pressure_raw)
{
    memset(registers, 0, sizeof(registers));
    registers[0x01U] = 0x50U;
    registers[0x27U] = 0x11U;
    registers[0x28U] = 0x02U;
    registers[0x1DU] = (uint8_t)temperature_raw;
    registers[0x1EU] = (uint8_t)(temperature_raw >> 8U);
    registers[0x1FU] = (uint8_t)(temperature_raw >> 16U);
    registers[0x20U] = (uint8_t)pressure_raw;
    registers[0x21U] = (uint8_t)(pressure_raw >> 8U);
    registers[0x22U] = (uint8_t)(pressure_raw >> 16U);
    corely_host_i2c_chip(CORELY_BMP580_ADDRESS, registers, CORELY_HOST_I2C_AUTO_INCREMENT);
}

static void bme280_registers(uint32_t adc_t, uint32_t adc_p, uint16_t adc_h)
{
    static const int32_t pressure[9] = {36477, -10685, 3024, 2855, 140, -7, 15500, -14600, 6000};

    memset(registers, 0, sizeof(registers));
    registers[0xD0U] = 0x60U;
    put_le16(0x88U, 27504);
    put_le16(0x8AU, 26435);
    put_le16(0x8CU, -1000);
    for (uint8_t i = 0U; i < 9U; i++)
    {
        put_le16((uint8_t)(0x8EU + (2U * i)), pressure[i]);
    }
    registers[0xA1U] = 75U;
    put_le16(0xE1U, 362);
    registers[0xE3U] = 0U;
    registers[0xE4U] = (uint8_t)(324U >> 4U);
    registers[0xE5U] = (uint8_t)(324U & 0x0FU);
    registers[0xE6U] = 0U;
    registers[0xE7U] = 30U;
    put_be20(0xF7U, adc_p);
    put_be20(0xFAU, adc_t);
    registers[0xFDU] = (uint8_t)(adc_h >> 8U);
    registers[0xFEU] = (uint8_t)adc_h;
    corely_host_i2c_chip(CORELY_BME280_ADDRESS, registers, CORELY_HOST_I2C_ADDRESS_PAIRS);
}

static bool wrote(uint8_t address, uint8_t reg, uint8_t value)
{
    const corely_host_i2c_write_t *writes = NULL;
    size_t count = corely_host_i2c_logged(&writes);

    for (size_t i = 0U; i < count; i++)
    {
        if ((writes[i].address == address) && (writes[i].reg == reg) && (writes[i].value == value))
        {
            return true;
        }
    }
    return false;
}

static bool ever_set(uint8_t address, uint8_t reg, uint8_t bits)
{
    const corely_host_i2c_write_t *writes = NULL;
    size_t count = corely_host_i2c_logged(&writes);

    for (size_t i = 0U; i < count; i++)
    {
        if ((writes[i].address == address) && (writes[i].reg == reg) &&
            ((writes[i].value & bits) != 0U))
        {
            return true;
        }
    }
    return false;
}

void setUp(void)
{
    corely_host_os_reset(0U);
    corely_host_i2c_script(NULL, 0U);
    memset(&bmp, 0, sizeof(bmp));
    memset(&bme, 0, sizeof(bme));
}

void tearDown(void)
{
}

static void test_bmp580_reads_compensated_temperature_and_pressure(void)
{
    corely_pressure_t reading = {0, 0U};

    bmp580_registers(25U * 65536U, 101325U * 64U);

    TEST_ASSERT_EQUAL(CORELY_OK, corely_bmp580_open(&bmp, CORELY_BMP580_ADDRESS));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_bmp580_read(&bmp, &reading));

    TEST_ASSERT_EQUAL_INT32(25000, reading.temperature_mc);
    TEST_ASSERT_EQUAL_UINT32(101325U, reading.pressure_pa);
}

static void test_bmp580_reads_a_temperature_below_zero(void)
{
    corely_pressure_t reading = {0, 0U};

    bmp580_registers(0x1000000U - (10U * 65536U) - 32768U, 90000U * 64U);

    TEST_ASSERT_EQUAL(CORELY_OK, corely_bmp580_open(&bmp, CORELY_BMP580_ADDRESS));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_bmp580_read(&bmp, &reading));

    TEST_ASSERT_EQUAL_INT32(-10500, reading.temperature_mc);
    TEST_ASSERT_EQUAL_UINT32(90000U, reading.pressure_pa);
}

static void test_bmp580_resets_enables_data_ready_and_never_enables_its_interrupt_pin(void)
{
    corely_pressure_t reading = {0, 0U};

    bmp580_registers(25U * 65536U, 101325U * 64U);
    TEST_ASSERT_EQUAL(CORELY_OK, corely_bmp580_open(&bmp, CORELY_BMP580_ADDRESS));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_bmp580_read(&bmp, &reading));

    TEST_ASSERT_TRUE(wrote(CORELY_BMP580_ADDRESS, BMP_CMD, SOFT_RESET));
    TEST_ASSERT_TRUE(ever_set(CORELY_BMP580_ADDRESS, BMP_INT_SOURCE, 0x01U));
    TEST_ASSERT_FALSE(ever_set(CORELY_BMP580_ADDRESS, BMP_INT_CONFIG, BMP_INT_ENABLE));
}

static void test_bmp580_open_is_not_found_for_another_chip_or_no_chip(void)
{
    bmp580_registers(0U, 0U);
    registers[0x01U] = 0x60U;
    TEST_ASSERT_EQUAL(CORELY_E_NOT_FOUND, corely_bmp580_open(&bmp, CORELY_BMP580_ADDRESS));

    corely_host_i2c_script(NULL, 0U);
    TEST_ASSERT_NOT_EQUAL(CORELY_OK, corely_bmp580_open(&bmp, CORELY_BMP580_ADDRESS));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_bmp580_open(NULL, CORELY_BMP580_ADDRESS));
}

static void test_bmp580_read_times_out_when_data_never_becomes_ready(void)
{
    corely_pressure_t reading = {0, 0U};

    bmp580_registers(25U * 65536U, 101325U * 64U);
    TEST_ASSERT_EQUAL(CORELY_OK, corely_bmp580_open(&bmp, CORELY_BMP580_ADDRESS));
    registers[0x27U] = 0x00U;

    TEST_ASSERT_EQUAL(CORELY_E_TIMEOUT, corely_bmp580_read(&bmp, &reading));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_bmp580_read(&bmp, NULL));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_bmp580_read(NULL, &reading));
}

static void test_bme280_matches_bosch_integer_code_and_the_datasheet_example(void)
{
    corely_weather_t reading = {0, 0, 0U};

    bme280_registers(519888U, 415148U, 30000U);

    TEST_ASSERT_EQUAL(CORELY_OK, corely_bme280_open(&bme, CORELY_BME280_ADDRESS));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_bme280_read(&bme, &reading));

    TEST_ASSERT_EQUAL_INT32(25080, reading.temperature_mc);
    TEST_ASSERT_EQUAL_UINT32(100654U, reading.pressure_pa);
    TEST_ASSERT_UINT32_WITHIN(3U, DATASHEET_PRESSURE_PA, reading.pressure_pa);
    TEST_ASSERT_EQUAL_INT32(51958, reading.humidity_mpct);
}

static void test_bme280_resets_and_forces_one_measurement(void)
{
    corely_weather_t reading = {0, 0, 0U};

    bme280_registers(519888U, 415148U, 30000U);
    TEST_ASSERT_EQUAL(CORELY_OK, corely_bme280_open(&bme, CORELY_BME280_ADDRESS));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_bme280_read(&bme, &reading));

    TEST_ASSERT_TRUE(wrote(CORELY_BME280_ADDRESS, 0xE0U, SOFT_RESET));
    TEST_ASSERT_TRUE(ever_set(CORELY_BME280_ADDRESS, BME_CTRL_MEAS, 0x01U));
    TEST_ASSERT_GREATER_THAN_UINT32(0U, corely_now_ms());
}

static void test_bme280_that_lost_its_power_is_told_what_to_measure_again(void)
{
    corely_weather_t reading = {0, 0, 0U};

    bme280_registers(519888U, 415148U, 30000U);
    TEST_ASSERT_EQUAL(CORELY_OK, corely_bme280_open(&bme, CORELY_BME280_ADDRESS));
    registers[BME_CTRL_HUM] = 0U;
    registers[BME_CTRL_MEAS] = 0U;
    TEST_ASSERT_EQUAL(CORELY_OK, corely_bme280_read(&bme, &reading));

    TEST_ASSERT_EQUAL_HEX8(0x01U, registers[BME_CTRL_HUM]);
    TEST_ASSERT_EQUAL_HEX8(0x25U, registers[BME_CTRL_MEAS]);
}

static void test_bme280_refuses_a_reading_on_a_compensation_clamp(void)
{
    corely_weather_t reading = {0, 0, 0U};

    bme280_registers(519888U, 415148U, 0U);
    TEST_ASSERT_EQUAL(CORELY_OK, corely_bme280_open(&bme, CORELY_BME280_ADDRESS));

    TEST_ASSERT_EQUAL(CORELY_E_IO, corely_bme280_read(&bme, &reading));
}

static void test_bme280_reads_air_that_is_saturated(void)
{
    corely_weather_t reading = {0, 0, 0U};

    bme280_registers(519888U, 415148U, 65535U);
    TEST_ASSERT_EQUAL(CORELY_OK, corely_bme280_open(&bme, CORELY_BME280_ADDRESS));

    TEST_ASSERT_EQUAL(CORELY_OK, corely_bme280_read(&bme, &reading));
    TEST_ASSERT_EQUAL_INT32(100000, reading.humidity_mpct);
    TEST_ASSERT_EQUAL_INT32(25080, reading.temperature_mc);
}

static void test_bme280_open_is_not_found_for_another_chip(void)
{
    corely_weather_t reading = {0, 0, 0U};

    bme280_registers(519888U, 415148U, 30000U);
    registers[0xD0U] = 0x58U;

    TEST_ASSERT_EQUAL(CORELY_E_NOT_FOUND, corely_bme280_open(&bme, CORELY_BME280_ADDRESS));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_bme280_open(NULL, CORELY_BME280_ADDRESS));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_bme280_read(&bme, NULL));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_bme280_read(NULL, &reading));
}

static void test_bme280_passes_on_a_bus_failure(void)
{
    corely_weather_t reading = {0, 0, 0U};

    bme280_registers(519888U, 415148U, 30000U);
    TEST_ASSERT_EQUAL(CORELY_OK, corely_bme280_open(&bme, CORELY_BME280_ADDRESS));
    corely_host_i2c_script(NULL, 0U);

    TEST_ASSERT_EQUAL(CORELY_E_IO, corely_bme280_read(&bme, &reading));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_bmp580_reads_compensated_temperature_and_pressure);
    RUN_TEST(test_bmp580_reads_a_temperature_below_zero);
    RUN_TEST(test_bmp580_resets_enables_data_ready_and_never_enables_its_interrupt_pin);
    RUN_TEST(test_bmp580_open_is_not_found_for_another_chip_or_no_chip);
    RUN_TEST(test_bmp580_read_times_out_when_data_never_becomes_ready);
    RUN_TEST(test_bme280_matches_bosch_integer_code_and_the_datasheet_example);
    RUN_TEST(test_bme280_resets_and_forces_one_measurement);
    RUN_TEST(test_bme280_that_lost_its_power_is_told_what_to_measure_again);
    RUN_TEST(test_bme280_refuses_a_reading_on_a_compensation_clamp);
    RUN_TEST(test_bme280_reads_air_that_is_saturated);
    RUN_TEST(test_bme280_open_is_not_found_for_another_chip);
    RUN_TEST(test_bme280_passes_on_a_bus_failure);
    return UNITY_END();
}
