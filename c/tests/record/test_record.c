#include <stdint.h>
#include <string.h>

#include "corely/record.h"
#include "corely/status.h"
#include "unity.h"

typedef struct
{
    uint32_t seq;
    uint16_t boots;
    uint16_t reads;
} older_t;

typedef struct
{
    uint32_t seq;
    uint16_t boots;
    uint16_t reads;
    uint32_t alerts;
} newer_t;

static uint8_t bytes[64];
static size_t written;

void setUp(void)
{
    memset(bytes, 0xA5, sizeof(bytes));
    written = 0U;
}

void tearDown(void)
{
}

static corely_status_t write_fields(const void *fields, size_t length)
{
    const corely_record_t record = {1U, fields, length};

    return corely_record_write(bytes, sizeof(bytes), &record, &written);
}

static corely_status_t read_fields(void *fields, size_t length)
{
    const corely_record_target_t target = {1U, fields, length};

    return corely_record_read(bytes, sizeof(bytes), &target);
}

static void test_a_record_reads_back_as_written(void)
{
    const newer_t given = {7U, 8U, 9U, 10U};
    newer_t got = {0};

    TEST_ASSERT_EQUAL(CORELY_OK, write_fields(&given, sizeof(given)));
    TEST_ASSERT_EQUAL_size_t(sizeof(given) + CORELY_RECORD_OVERHEAD, written);
    TEST_ASSERT_EQUAL(CORELY_OK, read_fields(&got, sizeof(got)));
    TEST_ASSERT_EQUAL_MEMORY(&given, &got, sizeof(given));
}

static void test_a_newer_firmware_reads_an_older_record_and_defaults_the_rest(void)
{
    const older_t given = {7U, 8U, 9U};
    newer_t got = {0U, 0U, 0U, 99U};

    TEST_ASSERT_EQUAL(CORELY_OK, write_fields(&given, sizeof(given)));
    TEST_ASSERT_EQUAL(CORELY_OK, read_fields(&got, sizeof(got)));
    TEST_ASSERT_EQUAL_UINT32(7U, got.seq);
    TEST_ASSERT_EQUAL_UINT32(99U, got.alerts);
}

static void test_an_older_firmware_reads_what_it_knows_of_a_newer_record(void)
{
    const newer_t given = {7U, 8U, 9U, 10U};
    older_t got = {0};

    TEST_ASSERT_EQUAL(CORELY_OK, write_fields(&given, sizeof(given)));
    TEST_ASSERT_EQUAL(CORELY_OK, read_fields(&got, sizeof(got)));
    TEST_ASSERT_EQUAL_UINT16(9U, got.reads);
}

static void test_any_changed_byte_makes_the_record_missing(void)
{
    const newer_t given = {7U, 8U, 9U, 10U};

    for (size_t i = 0U; i < (sizeof(given) + CORELY_RECORD_OVERHEAD); i++)
    {
        newer_t got = {0U, 0U, 0U, 99U};

        TEST_ASSERT_EQUAL(CORELY_OK, write_fields(&given, sizeof(given)));
        bytes[i] ^= 0x10U;
        TEST_ASSERT_EQUAL(CORELY_E_NOT_FOUND, read_fields(&got, sizeof(got)));
        TEST_ASSERT_EQUAL_UINT32(99U, got.alerts);
    }
}

static void test_memory_never_written_is_missing(void)
{
    newer_t got;
    const corely_record_target_t target = {1U, &got, sizeof(got)};

    TEST_ASSERT_EQUAL(CORELY_E_NOT_FOUND, read_fields(&got, sizeof(got)));
    memset(bytes, 0, sizeof(bytes));
    TEST_ASSERT_EQUAL(CORELY_E_NOT_FOUND, read_fields(&got, sizeof(got)));
    memset(bytes, 1, sizeof(bytes));
    TEST_ASSERT_EQUAL(CORELY_E_NOT_FOUND, read_fields(&got, sizeof(got)));
    TEST_ASSERT_EQUAL(CORELY_E_NOT_FOUND, corely_record_read(bytes, 6U, &target));
}

static void test_a_record_that_does_not_fit_is_too_large(void)
{
    static uint8_t large[UINT16_MAX + 1U];
    static uint8_t room[sizeof(large) + CORELY_RECORD_OVERHEAD];
    const corely_record_t record = {1U, large, sizeof(large)};

    TEST_ASSERT_EQUAL(CORELY_E_TOO_LARGE,
                      corely_record_write(room, sizeof(room), &record, &written));
    TEST_ASSERT_EQUAL(CORELY_E_TOO_LARGE, write_fields(large, sizeof(bytes) - 6U));
    TEST_ASSERT_EQUAL(CORELY_OK, write_fields(large, sizeof(bytes) - 7U));
}

static void test_missing_arguments_are_invalid(void)
{
    newer_t got;
    const corely_record_t record = {1U, &got, sizeof(got)};
    const corely_record_t no_fields = {1U, NULL, 4U};
    const corely_record_target_t target = {1U, &got, sizeof(got)};
    const corely_record_target_t no_target = {1U, NULL, 4U};

    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_record_write(NULL, 64U, &record, &written));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_record_write(bytes, 64U, NULL, &written));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_record_write(bytes, 64U, &no_fields, &written));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_record_write(bytes, 64U, &record, NULL));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_record_read(NULL, 64U, &target));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_record_read(bytes, 64U, NULL));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_record_read(bytes, 64U, &no_target));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_a_record_reads_back_as_written);
    RUN_TEST(test_a_newer_firmware_reads_an_older_record_and_defaults_the_rest);
    RUN_TEST(test_an_older_firmware_reads_what_it_knows_of_a_newer_record);
    RUN_TEST(test_any_changed_byte_makes_the_record_missing);
    RUN_TEST(test_memory_never_written_is_missing);
    RUN_TEST(test_a_record_that_does_not_fit_is_too_large);
    RUN_TEST(test_missing_arguments_are_invalid);
    return UNITY_END();
}
