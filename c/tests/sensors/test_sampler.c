#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "corely/log.h"
#include "corely/sampler.h"
#include "corely/status.h"
#include "unity.h"

#define LINES_MAX 16U
#define LINE_LENGTH 128U

typedef struct
{
    corely_status_t open_result;
    corely_status_t read_result;
    int32_t value;
    uint8_t count;
    uint32_t opens;
    uint32_t reads;
} fake_part_t;

static char lines[LINES_MAX][LINE_LENGTH];
static size_t line_count;
static corely_log_t log_state;
static corely_logger_t logger = {&log_state, "sensors"};
static fake_part_t fakes[2];
static corely_sensor_part_t parts[2];
static corely_sensor_t sensors[2];
static corely_sampler_t sampler;
static uint32_t recoveries;
static corely_status_t recover_result;

static corely_status_t sink(void *context, corely_log_level_t level, const char *line,
                            size_t length)
{
    (void)context;
    (void)level;
    if (line_count < LINES_MAX)
    {
        size_t kept = (length < (LINE_LENGTH - 1U)) ? length : (LINE_LENGTH - 1U);
        memcpy(lines[line_count], line, kept);
        lines[line_count][kept] = '\0';
        line_count++;
    }
    return CORELY_OK;
}

static corely_status_t fake_open(void *context)
{
    fake_part_t *fake = (fake_part_t *)context;

    fake->opens++;
    return fake->open_result;
}

static corely_status_t fake_read(void *context, corely_sensor_values_t *values)
{
    fake_part_t *fake = (fake_part_t *)context;

    fake->reads++;
    values->value[0] = fake->value;
    values->count = fake->count;
    return fake->read_result;
}

static corely_status_t fake_recover(void *context)
{
    (void)context;
    recoveries++;
    return recover_result;
}

static bool logged(const char *text)
{
    for (size_t i = 0U; i < line_count; i++)
    {
        if (strstr(lines[i], text) != NULL)
        {
            return true;
        }
    }
    return false;
}

static corely_status_t start(size_t count, bool with_recovery)
{
    corely_sampler_config_t config = {&logger, 3U, 2U, NULL, NULL};

    if (with_recovery)
    {
        config.recover = fake_recover;
    }
    return corely_sampler_init(&sampler, &config, parts, sensors, count);
}

static void sample_times(uint32_t times)
{
    for (uint32_t i = 0U; i < times; i++)
    {
        corely_sampler_sample(&sampler);
    }
}

void setUp(void)
{
    static const char *const names[2] = {"SHT40", "BMP580"};
    corely_log_config_t config = {1U, CORELY_LOG_DEBUG, sink, NULL, NULL, NULL};

    line_count = 0U;
    recoveries = 0U;
    recover_result = CORELY_OK;
    TEST_ASSERT_EQUAL(CORELY_OK, corely_log_init(&log_state, &config));
    for (size_t i = 0U; i < 2U; i++)
    {
        fake_part_t made = {CORELY_OK, CORELY_OK, (int32_t)(10 * (i + 1U)), 1U, 0U, 0U};
        corely_sensor_part_t part = {names[i], fake_open, fake_read, &fakes[i], 0U};
        fakes[i] = made;
        parts[i] = part;
    }
}

void tearDown(void)
{
}

static void test_init_opens_every_part_and_a_sample_reads_them(void)
{
    corely_sensor_values_t values;

    TEST_ASSERT_EQUAL(CORELY_OK, start(2U, true));
    TEST_ASSERT_EQUAL_UINT32(1U, fakes[0].opens);
    TEST_ASSERT_EQUAL_UINT32(1U, fakes[1].opens);
    TEST_ASSERT_EQUAL(CORELY_E_STATE, corely_sampler_latest(&sampler, 0U, &values));

    corely_sampler_sample(&sampler);

    TEST_ASSERT_EQUAL(CORELY_OK, corely_sampler_latest(&sampler, 1U, &values));
    TEST_ASSERT_EQUAL_INT32(20, values.value[0]);
    TEST_ASSERT_EQUAL_UINT8(1U, values.count);
    TEST_ASSERT_EQUAL_size_t(0U, line_count);
}

static void test_a_failure_is_logged_once_and_its_recovery_after_steady_reads(void)
{
    corely_sensor_values_t values;

    TEST_ASSERT_EQUAL(CORELY_OK, start(2U, true));
    fakes[0].read_result = CORELY_E_TIMEOUT;
    sample_times(2U);

    TEST_ASSERT_EQUAL(CORELY_E_TIMEOUT, corely_sampler_latest(&sampler, 0U, &values));
    TEST_ASSERT_EQUAL_UINT32(2U, sensors[0].failures);
    TEST_ASSERT_EQUAL_size_t(1U, line_count);
    TEST_ASSERT_TRUE(logged("SHT40 failing: "));

    fakes[0].read_result = CORELY_OK;
    corely_sampler_sample(&sampler);
    TEST_ASSERT_EQUAL(CORELY_OK, corely_sampler_latest(&sampler, 0U, &values));
    TEST_ASSERT_EQUAL_size_t(1U, line_count);
    corely_sampler_sample(&sampler);
    TEST_ASSERT_TRUE(logged("SHT40 recovered after 2 failures"));
}

static void test_a_failing_part_is_reopened_every_few_failures(void)
{
    TEST_ASSERT_EQUAL(CORELY_OK, start(2U, true));
    fakes[1].read_result = CORELY_E_IO;
    sample_times(6U);

    TEST_ASSERT_EQUAL_UINT32(3U, fakes[1].opens);
    TEST_ASSERT_EQUAL_UINT32(2U, sensors[1].reopens);
    TEST_ASSERT_EQUAL_UINT32(1U, fakes[0].opens);
    TEST_ASSERT_EQUAL_UINT32(0U, recoveries);
}

static void test_a_reopen_that_fails_is_not_counted(void)
{
    TEST_ASSERT_EQUAL(CORELY_OK, start(2U, true));
    fakes[1].read_result = CORELY_E_IO;
    fakes[1].open_result = CORELY_E_IO;
    sample_times(3U);

    TEST_ASSERT_EQUAL_UINT32(2U, fakes[1].opens);
    TEST_ASSERT_EQUAL_UINT32(0U, sensors[1].reopens);
}

static void test_the_same_reading_too_long_is_a_stuck_fault_until_reopened(void)
{
    corely_sensor_values_t values;

    parts[0].stuck_after = 2U;
    TEST_ASSERT_EQUAL(CORELY_OK, start(1U, false));
    sample_times(2U);
    TEST_ASSERT_EQUAL(CORELY_OK, corely_sampler_latest(&sampler, 0U, &values));

    corely_sampler_sample(&sampler);
    TEST_ASSERT_EQUAL(CORELY_E_STATE, corely_sampler_latest(&sampler, 0U, &values));
    TEST_ASSERT_TRUE(logged("SHT40 failing: the same reading over and over"));

    fakes[0].value = 11;
    corely_sampler_sample(&sampler);
    TEST_ASSERT_EQUAL(CORELY_OK, corely_sampler_latest(&sampler, 0U, &values));
    TEST_ASSERT_EQUAL_INT32(11, values.value[0]);
}

static void test_every_part_failing_recovers_the_bus_and_reopens_them_all(void)
{
    corely_sensor_values_t values;

    TEST_ASSERT_EQUAL(CORELY_OK, start(2U, true));
    fakes[0].read_result = CORELY_E_TIMEOUT;
    fakes[1].read_result = CORELY_E_TIMEOUT;
    sample_times(2U);
    TEST_ASSERT_EQUAL_UINT32(0U, recoveries);

    corely_sampler_sample(&sampler);
    TEST_ASSERT_EQUAL_UINT32(1U, recoveries);
    TEST_ASSERT_EQUAL_UINT32(1U, sampler.bus_recoveries);
    TEST_ASSERT_EQUAL_UINT32(2U, fakes[0].opens);
    TEST_ASSERT_EQUAL_UINT32(2U, fakes[1].opens);
    TEST_ASSERT_TRUE(logged("I2C bus failing: "));

    recover_result = CORELY_E_IO;
    sample_times(3U);
    TEST_ASSERT_EQUAL_UINT32(2U, recoveries);
    TEST_ASSERT_EQUAL_UINT32(1U, sampler.bus_recoveries);

    fakes[1].read_result = CORELY_OK;
    corely_sampler_sample(&sampler);
    TEST_ASSERT_TRUE(logged("I2C bus recovered after 2 failures"));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_sampler_latest(&sampler, 1U, &values));
}

static void test_without_a_bus_recovery_each_part_is_reopened(void)
{
    TEST_ASSERT_EQUAL(CORELY_OK, start(2U, false));
    fakes[0].read_result = CORELY_E_TIMEOUT;
    fakes[1].read_result = CORELY_E_TIMEOUT;
    sample_times(3U);

    TEST_ASSERT_EQUAL_UINT32(0U, recoveries);
    TEST_ASSERT_EQUAL_UINT32(1U, sensors[0].reopens);
    TEST_ASSERT_EQUAL_UINT32(1U, sensors[1].reopens);
}

static void test_a_part_that_does_not_open_starts_failing(void)
{
    corely_sensor_values_t values;

    fakes[0].open_result = CORELY_E_NOT_FOUND;
    TEST_ASSERT_EQUAL(CORELY_OK, start(2U, true));

    TEST_ASSERT_EQUAL(CORELY_E_NOT_FOUND, corely_sampler_latest(&sampler, 0U, &values));
    TEST_ASSERT_EQUAL_UINT32(1U, sensors[0].consecutive);
    TEST_ASSERT_TRUE(logged("SHT40 failing: "));
}

static void test_too_many_values_is_a_fault(void)
{
    corely_sensor_values_t values;

    fakes[0].count = (uint8_t)(CORELY_SENSOR_VALUES_MAX + 1U);
    TEST_ASSERT_EQUAL(CORELY_OK, start(1U, false));
    corely_sampler_sample(&sampler);

    TEST_ASSERT_EQUAL(CORELY_E_TOO_LARGE, corely_sampler_latest(&sampler, 0U, &values));
}

static void test_bad_arguments_are_invalid(void)
{
    corely_sensor_values_t values;
    corely_sampler_config_t config = {&logger, 0U, 2U, NULL, NULL};

    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_sampler_init(&sampler, &config, parts, sensors, 2U));
    config.reopen_after = 3U;
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_sampler_init(NULL, &config, parts, sensors, 2U));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_sampler_init(&sampler, NULL, parts, sensors, 2U));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_sampler_init(&sampler, &config, NULL, sensors, 2U));
    parts[1].read = NULL;
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_sampler_init(&sampler, &config, parts, sensors, 2U));
    config.logger = NULL;
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_sampler_init(&sampler, &config, parts, sensors, 1U));

    TEST_ASSERT_EQUAL(CORELY_OK, start(1U, false));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_sampler_latest(&sampler, 1U, &values));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_sampler_latest(&sampler, 0U, NULL));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_sampler_latest(NULL, 0U, &values));
    corely_sampler_sample(NULL);
}

static void test_an_empty_sampler_never_recovers_the_bus(void)
{
    TEST_ASSERT_EQUAL(CORELY_OK, start(0U, true));
    sample_times(3U);

    TEST_ASSERT_EQUAL_UINT32(0U, recoveries);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_init_opens_every_part_and_a_sample_reads_them);
    RUN_TEST(test_a_failure_is_logged_once_and_its_recovery_after_steady_reads);
    RUN_TEST(test_a_failing_part_is_reopened_every_few_failures);
    RUN_TEST(test_a_reopen_that_fails_is_not_counted);
    RUN_TEST(test_the_same_reading_too_long_is_a_stuck_fault_until_reopened);
    RUN_TEST(test_every_part_failing_recovers_the_bus_and_reopens_them_all);
    RUN_TEST(test_without_a_bus_recovery_each_part_is_reopened);
    RUN_TEST(test_a_part_that_does_not_open_starts_failing);
    RUN_TEST(test_too_many_values_is_a_fault);
    RUN_TEST(test_bad_arguments_are_invalid);
    RUN_TEST(test_an_empty_sampler_never_recovers_the_bus);
    return UNITY_END();
}
