#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "corely/bootguard.h"
#include "corely/status.h"
#include "unity.h"

static corely_bootguard_t guard;
static corely_bootguard_record_t saved;

static void boot(corely_boot_reason_t reason)
{
    TEST_ASSERT_EQUAL(CORELY_OK, corely_bootguard_boot(&guard, &saved, reason));
    (void)corely_bootguard_take(&guard, &saved);
}

void setUp(void)
{
    memset(&guard, 0, sizeof(guard));
    memset(&saved, 0, sizeof(saved));
}

void tearDown(void)
{
}

static void test_the_boot_after_three_short_boots_is_safe_mode(void)
{
    boot(CORELY_BOOT_PANIC);
    boot(CORELY_BOOT_OTHER);
    boot(CORELY_BOOT_BROWNOUT);
    TEST_ASSERT_FALSE(guard.safe_mode);

    boot(CORELY_BOOT_OTHER);
    TEST_ASSERT_TRUE(guard.safe_mode);
}

static void test_a_stable_boot_clears_the_short_count(void)
{
    corely_bootguard_record_t record;

    boot(CORELY_BOOT_OTHER);
    boot(CORELY_BOOT_OTHER);
    corely_bootguard_stable(&guard);
    TEST_ASSERT_TRUE(corely_bootguard_take(&guard, &record));
    TEST_ASSERT_EQUAL_UINT8(0U, record.short_boots);
    saved = record;

    boot(CORELY_BOOT_OTHER);
    boot(CORELY_BOOT_OTHER);
    boot(CORELY_BOOT_OTHER);
    TEST_ASSERT_FALSE(guard.safe_mode);
}

static void test_the_power_coming_and_going_is_never_a_short_boot(void)
{
    for (uint32_t i = 0U; i < 10U; i++)
    {
        boot(CORELY_BOOT_POWER_ON);
        TEST_ASSERT_FALSE(guard.safe_mode);
    }
    TEST_ASSERT_EQUAL_UINT8(0U, saved.short_boots);
}

static void test_deep_sleep_wakes_write_nothing_and_never_count(void)
{
    corely_bootguard_record_t record;

    for (uint32_t i = 0U; i < 10U; i++)
    {
        TEST_ASSERT_EQUAL(CORELY_OK, corely_bootguard_boot(&guard, &saved, CORELY_BOOT_DEEP_SLEEP));
        corely_bootguard_ending(&guard, 2000U);
        TEST_ASSERT_FALSE(corely_bootguard_take(&guard, &record));
    }
    TEST_ASSERT_FALSE(guard.safe_mode);
}

static void test_a_normal_end_before_sixty_seconds_is_not_short(void)
{
    boot(CORELY_BOOT_OTHER);
    corely_bootguard_ending(&guard, 5000U);
    (void)corely_bootguard_take(&guard, &saved);

    TEST_ASSERT_EQUAL_UINT8(0U, saved.short_boots);
    TEST_ASSERT_TRUE(guard.stable);
}

static void test_the_sixth_crash_within_a_day_of_uptime_is_safe_mode(void)
{
    for (uint32_t i = 0U; i < 5U; i++)
    {
        boot((i % 2U) == 0U ? CORELY_BOOT_PANIC : CORELY_BOOT_WATCHDOG);
        corely_bootguard_stable(&guard);
        (void)corely_bootguard_take(&guard, &saved);
        TEST_ASSERT_FALSE(guard.safe_mode);
    }
    boot(CORELY_BOOT_PANIC);
    TEST_ASSERT_TRUE(guard.safe_mode);
}

static void test_a_day_of_running_forgets_crashes_without_an_ending(void)
{
    corely_bootguard_record_t record;

    boot(CORELY_BOOT_PANIC);
    for (uint32_t hour = 0U; hour < 23U; hour++)
    {
        corely_bootguard_ran(&guard, 3600000U);
    }
    TEST_ASSERT_TRUE(corely_bootguard_take(&guard, &record));
    TEST_ASSERT_EQUAL_UINT8(1U, record.crashes);
    TEST_ASSERT_EQUAL_UINT8(1U, record.short_boots);
    corely_bootguard_ran(&guard, 3600000U);
    TEST_ASSERT_TRUE(corely_bootguard_take(&guard, &record));
    TEST_ASSERT_EQUAL_UINT8(0U, record.crashes);
    corely_bootguard_ran(&guard, 3600000U);
    TEST_ASSERT_FALSE(corely_bootguard_take(&guard, &record));
}

static void test_a_day_of_uptime_forgets_the_crashes(void)
{
    corely_bootguard_record_t record;

    boot(CORELY_BOOT_PANIC);
    corely_bootguard_ending(&guard, 86399999U);
    TEST_ASSERT_TRUE(corely_bootguard_take(&guard, &record));
    TEST_ASSERT_EQUAL_UINT8(1U, record.crashes);
    TEST_ASSERT_EQUAL_UINT32(86399U, record.crash_uptime_s);
    saved = record;

    boot(CORELY_BOOT_DEEP_SLEEP);
    corely_bootguard_ending(&guard, 1000U);
    TEST_ASSERT_TRUE(corely_bootguard_take(&guard, &record));
    TEST_ASSERT_EQUAL_UINT8(0U, record.crashes);
    TEST_ASSERT_EQUAL_UINT32(0U, record.crash_uptime_s);
}

static void test_counts_saturate_instead_of_wrapping(void)
{
    corely_bootguard_record_t record;

    saved.short_boots = UINT8_MAX;
    saved.crashes = UINT8_MAX;
    saved.crash_uptime_s = UINT32_MAX - 1U;
    boot(CORELY_BOOT_WATCHDOG);
    TEST_ASSERT_TRUE(guard.safe_mode);
    TEST_ASSERT_EQUAL_UINT8(UINT8_MAX, saved.short_boots);

    guard.record.crash_uptime_s = 10U;
    guard.record.crashes = 1U;
    corely_bootguard_ending(&guard, UINT32_MAX);
    TEST_ASSERT_TRUE(corely_bootguard_take(&guard, &record));
    TEST_ASSERT_EQUAL_UINT8(0U, record.crashes);
}

static void test_clear_forgets_everything_for_leaving_safe_mode(void)
{
    corely_bootguard_record_t record;

    saved.short_boots = 9U;
    saved.crashes = 9U;
    boot(CORELY_BOOT_POWER_ON);
    corely_bootguard_clear(&guard);

    TEST_ASSERT_TRUE(corely_bootguard_take(&guard, &record));
    TEST_ASSERT_EQUAL_UINT8(0U, record.short_boots);
    TEST_ASSERT_EQUAL_UINT8(0U, record.crashes);
    TEST_ASSERT_FALSE(corely_bootguard_take(&guard, &record));
}

static void test_a_missing_record_starts_from_nothing(void)
{
    TEST_ASSERT_EQUAL(CORELY_OK, corely_bootguard_boot(&guard, NULL, CORELY_BOOT_OTHER));
    TEST_ASSERT_EQUAL_UINT8(1U, guard.record.short_boots);
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_bootguard_boot(NULL, &saved, CORELY_BOOT_POWER_ON));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID,
                      corely_bootguard_boot(&guard, &saved, (corely_boot_reason_t)0));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID,
                      corely_bootguard_boot(&guard, &saved, (corely_boot_reason_t)7));
    corely_bootguard_stable(NULL);
    corely_bootguard_ran(NULL, 1U);
    corely_bootguard_ending(NULL, 1U);
    corely_bootguard_clear(NULL);
    TEST_ASSERT_FALSE(corely_bootguard_take(NULL, &saved));
    TEST_ASSERT_FALSE(corely_bootguard_take(&guard, NULL));
}

static void test_the_record_round_trips_and_reads_older_and_newer_lengths(void)
{
    corely_bootguard_record_t record = {2U, 5U, 0x01020304U};
    corely_bootguard_record_t read;
    uint8_t bytes[CORELY_BOOTGUARD_RECORD_BYTES + 2U];
    static const uint8_t expected[CORELY_BOOTGUARD_RECORD_BYTES] = {1U, 8U, 2U, 5U, 4U, 3U, 2U, 1U};

    corely_bootguard_encode(&record, bytes);
    TEST_ASSERT_EQUAL_HEX8_ARRAY(expected, bytes, CORELY_BOOTGUARD_RECORD_BYTES);
    TEST_ASSERT_EQUAL(CORELY_OK, corely_bootguard_decode(&read, bytes, 8U));
    TEST_ASSERT_EQUAL_UINT32(0x01020304U, read.crash_uptime_s);
    TEST_ASSERT_EQUAL_UINT8(5U, read.crashes);

    bytes[1] = 4U;
    TEST_ASSERT_EQUAL(CORELY_OK, corely_bootguard_decode(&read, bytes, 4U));
    TEST_ASSERT_EQUAL_UINT8(5U, read.crashes);
    TEST_ASSERT_EQUAL_UINT32(0U, read.crash_uptime_s);

    bytes[1] = 10U;
    bytes[8] = 0xAAU;
    bytes[9] = 0xBBU;
    TEST_ASSERT_EQUAL(CORELY_OK, corely_bootguard_decode(&read, bytes, 10U));
    TEST_ASSERT_EQUAL_UINT32(0x01020304U, read.crash_uptime_s);
}

static void test_decode_refuses_a_record_it_cannot_trust(void)
{
    corely_bootguard_record_t read;
    uint8_t bytes[CORELY_BOOTGUARD_RECORD_BYTES] = {1U, 8U, 0U, 0U, 0U, 0U, 0U, 0U};

    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_bootguard_decode(&read, bytes, 7U));
    bytes[0] = 2U;
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_bootguard_decode(&read, bytes, 8U));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_bootguard_decode(&read, bytes, 1U));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_bootguard_decode(NULL, bytes, 8U));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_bootguard_decode(&read, NULL, 8U));
    corely_bootguard_encode(NULL, bytes);
    corely_bootguard_encode(&read, NULL);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_the_boot_after_three_short_boots_is_safe_mode);
    RUN_TEST(test_a_stable_boot_clears_the_short_count);
    RUN_TEST(test_the_power_coming_and_going_is_never_a_short_boot);
    RUN_TEST(test_a_day_of_running_forgets_crashes_without_an_ending);
    RUN_TEST(test_deep_sleep_wakes_write_nothing_and_never_count);
    RUN_TEST(test_a_normal_end_before_sixty_seconds_is_not_short);
    RUN_TEST(test_the_sixth_crash_within_a_day_of_uptime_is_safe_mode);
    RUN_TEST(test_a_day_of_uptime_forgets_the_crashes);
    RUN_TEST(test_counts_saturate_instead_of_wrapping);
    RUN_TEST(test_clear_forgets_everything_for_leaving_safe_mode);
    RUN_TEST(test_a_missing_record_starts_from_nothing);
    RUN_TEST(test_the_record_round_trips_and_reads_older_and_newer_lengths);
    RUN_TEST(test_decode_refuses_a_record_it_cannot_trust);
    return UNITY_END();
}
