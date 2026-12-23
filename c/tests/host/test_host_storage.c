#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "corely/host/flash.h"
#include "corely/host/store.h"
#include "corely/port/flash.h"
#include "corely/port/store.h"
#include "corely/ring.h"
#include "corely/status.h"
#include "unity.h"

static uint8_t out[CORELY_STORE_VALUE_MAX];
static const uint8_t value[] = {1U, 2U, 3U};

void setUp(void)
{
    corely_host_flash_reset();
    corely_host_store_reset();
}

void tearDown(void)
{
}

static void test_a_record_is_kept_replaced_and_erased(void)
{
    size_t length = 0U;

    TEST_ASSERT_EQUAL(CORELY_E_NOT_FOUND, corely_store_get("wifi", out, sizeof(out), &length));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_store_set("wifi", value, sizeof(value)));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_store_set("wifi", value, 2U));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_store_get("wifi", out, sizeof(out), &length));
    TEST_ASSERT_EQUAL_size_t(2U, length);
    TEST_ASSERT_EQUAL_MEMORY(value, out, 2U);
    TEST_ASSERT_EQUAL(CORELY_E_TOO_LARGE, corely_store_get("wifi", out, 1U, &length));
    TEST_ASSERT_EQUAL_UINT32(2U, corely_host_store_writes());
    TEST_ASSERT_EQUAL(CORELY_OK, corely_store_erase("wifi"));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_store_erase("wifi"));
    TEST_ASSERT_EQUAL(CORELY_E_NOT_FOUND, corely_store_get("wifi", out, sizeof(out), &length));
}

static void test_everything_is_erased_at_once(void)
{
    size_t length = 0U;

    TEST_ASSERT_EQUAL(CORELY_OK, corely_store_set("a", value, sizeof(value)));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_store_set("b", value, sizeof(value)));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_store_erase_all());
    TEST_ASSERT_EQUAL(CORELY_E_NOT_FOUND, corely_store_get("b", out, sizeof(out), &length));
}

static void test_the_store_refuses_what_a_board_would(void)
{
    char key[8];
    size_t length = 0U;

    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_store_set("", value, 1U));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_store_set("sixteen_letters_", value, 1U));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_store_set("a", NULL, 1U));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_store_get("a", NULL, 1U, &length));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_store_erase(NULL));
    TEST_ASSERT_EQUAL(CORELY_E_TOO_LARGE,
                      corely_store_set("a", out, (size_t)CORELY_STORE_VALUE_MAX + 1U));
    for (unsigned i = 0U; i < CORELY_HOST_STORE_RECORDS; i++)
    {
        (void)snprintf(key, sizeof(key), "k%u", i);
        TEST_ASSERT_EQUAL(CORELY_OK, corely_store_set(key, value, 1U));
    }
    TEST_ASSERT_EQUAL(CORELY_E_FULL, corely_store_set("more", value, 1U));
}

static void test_a_store_that_fails_says_so(void)
{
    size_t length = 0U;

    corely_host_store_fail(true);
    TEST_ASSERT_EQUAL(CORELY_E_IO, corely_store_set("a", value, 1U));
    TEST_ASSERT_EQUAL(CORELY_E_IO, corely_store_get("a", out, sizeof(out), &length));
    TEST_ASSERT_EQUAL(CORELY_E_IO, corely_store_erase("a"));
    TEST_ASSERT_EQUAL(CORELY_E_IO, corely_store_erase_all());
}

static void test_a_store_that_fails_part_way_keeps_what_it_had(void)
{
    size_t length = 0U;

    corely_host_store_fail_after(1U);
    TEST_ASSERT_EQUAL(CORELY_OK, corely_store_set("a", value, 1U));
    TEST_ASSERT_EQUAL(CORELY_E_IO, corely_store_set("b", value, 1U));
    TEST_ASSERT_EQUAL(CORELY_E_IO, corely_store_erase("a"));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_store_get("a", out, sizeof(out), &length));
    TEST_ASSERT_EQUAL(CORELY_E_NOT_FOUND, corely_store_get("b", out, sizeof(out), &length));
    corely_host_store_reset();
    TEST_ASSERT_EQUAL(CORELY_OK, corely_store_set("b", value, 1U));
}

static void test_a_ring_runs_on_a_partition_and_survives_a_restart(void)
{
    corely_ring_config_t config = {.record_bytes = 32U};
    corely_ring_t ring;
    uint8_t payload[CORELY_RING_PAYLOAD_MAX] = {7U};
    uint8_t read_back[CORELY_RING_PAYLOAD_MAX] = {0U};

    for (unsigned boot = 0U; boot < 2U; boot++)
    {
        TEST_ASSERT_EQUAL(CORELY_OK, corely_flash_open("held", &config.flash, &config.sectors));
        TEST_ASSERT_EQUAL(CORELY_OK, corely_ring_open(&ring, &config));
        if (boot == 0U)
        {
            TEST_ASSERT_EQUAL(CORELY_OK, corely_ring_append(&ring, payload));
        }
    }
    TEST_ASSERT_EQUAL(CORELY_OK, corely_ring_read(&ring, ring.start, read_back));
    TEST_ASSERT_EQUAL_UINT8(7U, read_back[0]);
    TEST_ASSERT_GREATER_THAN_UINT32(0U, corely_host_flash_erases());
}

static void test_flash_refuses_what_a_chip_would(void)
{
    corely_ring_flash_t flash;
    uint32_t sectors = 0U;
    bool is_blank = false;

    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_flash_open("", &flash, &sectors));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_flash_open("a", &flash, &sectors));
    TEST_ASSERT_EQUAL(CORELY_OK, flash.blank(flash.context, 0U, &is_blank, 16U));
    TEST_ASSERT_TRUE(is_blank);
    TEST_ASSERT_EQUAL(CORELY_OK, flash.write(flash.context, 0U, value, sizeof(value)));
    TEST_ASSERT_EQUAL(CORELY_E_STATE, flash.write(flash.context, 0U, value, sizeof(value)));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, flash.erase(flash.context, 16U));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID,
                      flash.read(flash.context, sectors * CORELY_RING_SECTOR_BYTES, out, 1U));
    TEST_ASSERT_EQUAL(CORELY_OK, flash.erase(flash.context, 0U));
    TEST_ASSERT_EQUAL(CORELY_OK, flash.write(flash.context, 0U, value, sizeof(value)));
    corely_host_flash_fail(true);
    TEST_ASSERT_EQUAL(CORELY_E_IO, flash.read(flash.context, 0U, out, 1U));
    for (unsigned i = 1U; i < CORELY_HOST_FLASH_PARTITIONS; i++)
    {
        const char name[2] = {(char)('a' + (int)i), '\0'};
        TEST_ASSERT_EQUAL(CORELY_OK, corely_flash_open(name, &flash, &sectors));
    }
    TEST_ASSERT_EQUAL(CORELY_E_NOT_FOUND, corely_flash_open("z", &flash, &sectors));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_a_record_is_kept_replaced_and_erased);
    RUN_TEST(test_everything_is_erased_at_once);
    RUN_TEST(test_the_store_refuses_what_a_board_would);
    RUN_TEST(test_a_store_that_fails_says_so);
    RUN_TEST(test_a_store_that_fails_part_way_keeps_what_it_had);
    RUN_TEST(test_a_ring_runs_on_a_partition_and_survives_a_restart);
    RUN_TEST(test_flash_refuses_what_a_chip_would);
    return UNITY_END();
}
