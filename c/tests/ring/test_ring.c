#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "corely/crc.h"
#include "corely/ring.h"
#include "corely/status.h"
#include "fake_flash.h"
#include "unity.h"

#define RECORD 32U
#define PAYLOAD (RECORD - CORELY_RING_OVERHEAD)
#define SLOTS ((CORELY_RING_SECTOR_BYTES - CORELY_RING_HEADER_BYTES) / RECORD)
#define MODEL_MAX 60000U
#define ROUNDS 400U

static corely_ring_t ring;
static corely_ring_config_t config;
static uint8_t model[MODEL_MAX];
static uint32_t random_state;

void setUp(void)
{
    flash_reset();
    config = flash_config(RECORD);
    memset(model, 0, sizeof(model));
    random_state = 2463534242U;
    TEST_ASSERT_EQUAL(CORELY_OK, corely_ring_open(&ring, &config));
}

void tearDown(void)
{
}

static uint32_t any(uint32_t below)
{
    random_state ^= random_state << 13U;
    random_state ^= random_state >> 17U;
    random_state ^= random_state << 5U;
    return random_state % below;
}

static corely_status_t append(uint8_t value)
{
    uint8_t payload[PAYLOAD];

    memset(payload, value, sizeof(payload));
    return corely_ring_append(&ring, payload);
}

static void append_many(uint32_t count)
{
    for (uint32_t i = 0U; i < count; i++)
    {
        TEST_ASSERT_EQUAL(CORELY_OK, append((uint8_t)(ring.next % 251U)));
    }
}

static void reopen(void)
{
    flash_off = false;
    flash_cut_in = FLASH_NEVER;
    TEST_ASSERT_EQUAL(CORELY_OK, corely_ring_open(&ring, &config));
}

static corely_status_t read_at(uint32_t index, uint8_t *value)
{
    uint8_t payload[PAYLOAD];
    corely_status_t status = corely_ring_read(&ring, index, payload);

    if (status == CORELY_OK)
    {
        *value = payload[0];
        for (size_t i = 0U; i < sizeof(payload); i++)
        {
            TEST_ASSERT_EQUAL_HEX8(payload[0], payload[i]);
        }
    }
    return status;
}

static void assert_reads(uint32_t index)
{
    uint8_t value = 0U;

    TEST_ASSERT_EQUAL(CORELY_OK, read_at(index, &value));
    TEST_ASSERT_EQUAL_UINT8(index % 251U, value);
}

static void test_a_new_ring_is_empty(void)
{
    uint8_t value = 0U;

    TEST_ASSERT_EQUAL_UINT32(PAYLOAD, corely_ring_payload(&ring));
    TEST_ASSERT_EQUAL_UINT32(0U, ring.start);
    TEST_ASSERT_EQUAL_UINT32(0U, ring.next);
    TEST_ASSERT_EQUAL(CORELY_E_NOT_FOUND, read_at(0U, &value));
}

static void test_records_read_back_after_a_restart(void)
{
    append_many(SLOTS + 5U);
    reopen();
    TEST_ASSERT_EQUAL_UINT32(SLOTS + 5U, ring.next);
    for (uint32_t i = 0U; i < (SLOTS + 5U); i++)
    {
        assert_reads(i);
    }
    append_many(1U);
    assert_reads(SLOTS + 5U);
}

static void test_a_full_sector_starts_the_next_after_a_restart(void)
{
    append_many(SLOTS);
    reopen();
    TEST_ASSERT_EQUAL_UINT32(SLOTS, ring.next);
    append_many(1U);
    assert_reads(0U);
    assert_reads(SLOTS);
}

static void test_the_oldest_sector_goes_when_the_ring_is_full(void)
{
    uint8_t value = 0U;

    append_many((FLASH_SECTORS * SLOTS) + 1U);
    TEST_ASSERT_EQUAL_UINT32(SLOTS, ring.start);
    TEST_ASSERT_EQUAL(CORELY_E_NOT_FOUND, read_at(SLOTS - 1U, &value));
    assert_reads(SLOTS);
    reopen();
    TEST_ASSERT_EQUAL_UINT32(SLOTS, ring.start);
    assert_reads(SLOTS);
    assert_reads(FLASH_SECTORS * SLOTS);
}

static void test_every_sector_wears_the_same(void)
{
    append_many(10U * FLASH_SECTORS * SLOTS);
    for (size_t i = 0U; i < FLASH_SECTORS; i++)
    {
        TEST_ASSERT_EQUAL_UINT32(10U, flash_erases[i]);
    }
}

static void test_what_is_consumed_stays_consumed(void)
{
    uint8_t value = 0U;

    append_many(10U);
    TEST_ASSERT_EQUAL(CORELY_OK, corely_ring_consume(&ring, 4U));
    TEST_ASSERT_EQUAL_UINT32(4U, ring.start);
    TEST_ASSERT_EQUAL(CORELY_E_NOT_FOUND, read_at(3U, &value));
    TEST_ASSERT_EQUAL(CORELY_E_NOT_FOUND, read_at(10U, &value));
    assert_reads(4U);
    append_many(1U);
    reopen();
    TEST_ASSERT_EQUAL_UINT32(4U, ring.start);
    assert_reads(11U);
    TEST_ASSERT_EQUAL(CORELY_OK, corely_ring_consume(&ring, ring.next));
    TEST_ASSERT_EQUAL_UINT32(ring.next, ring.start);
    reopen();
    TEST_ASSERT_EQUAL_UINT32(ring.next, ring.start);
    TEST_ASSERT_EQUAL_UINT32(13U, ring.next);
}

static void test_consuming_nothing_writes_nothing_and_past_the_end_is_invalid(void)
{
    append_many(2U);
    TEST_ASSERT_EQUAL(CORELY_OK, corely_ring_consume(&ring, 0U));
    TEST_ASSERT_EQUAL_UINT32(2U, ring.next);
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_ring_consume(&ring, 3U));
}

static void test_clear_forgets_every_record_and_goes_on_from_there(void)
{
    append_many(SLOTS + 1U);
    TEST_ASSERT_EQUAL(CORELY_OK, corely_ring_clear(&ring));
    TEST_ASSERT_EQUAL_UINT32(2U * SLOTS, ring.start);
    TEST_ASSERT_EQUAL_UINT32(2U * SLOTS, ring.next);
    append_many(1U);
    reopen();
    assert_reads(2U * SLOTS);
    TEST_ASSERT_EQUAL_UINT32(1U, flash_erases[FLASH_SECTORS - 1U]);
}

static void test_a_record_changed_in_flash_is_missing(void)
{
    uint8_t value = 0U;

    append_many(3U);
    flash_bytes[CORELY_RING_HEADER_BYTES + RECORD + 5U] ^= 1U;
    TEST_ASSERT_EQUAL(CORELY_E_NOT_FOUND, read_at(1U, &value));
    assert_reads(0U);
    assert_reads(2U);
}

static void test_failures_of_the_flash_come_back(void)
{
    uint8_t value = 0U;

    append_many(2U);
    flash_fails_reads = true;
    TEST_ASSERT_EQUAL(CORELY_E_IO, read_at(1U, &value));
    TEST_ASSERT_EQUAL(CORELY_E_IO, corely_ring_open(&ring, &config));
    flash_fails_reads = false;
    reopen();
    flash_off = true;
    TEST_ASSERT_EQUAL(CORELY_E_IO, append(1U));
    TEST_ASSERT_EQUAL(CORELY_E_IO, corely_ring_consume(&ring, 1U));
    TEST_ASSERT_EQUAL_UINT32(0U, ring.start);
    TEST_ASSERT_EQUAL(CORELY_E_IO, corely_ring_clear(&ring));
    TEST_ASSERT_EQUAL(CORELY_E_IO, append(1U));
}

static void refuse(const corely_ring_config_t *wrong)
{
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_ring_open(&ring, wrong));
    config = flash_config(RECORD);
}

static void test_a_ring_that_cannot_work_is_invalid(void)
{
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_ring_append(&ring, NULL));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_ring_read(&ring, 0U, NULL));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_ring_open(NULL, &config));
    refuse(NULL);
    config.sectors = 1U;
    refuse(&config);
    config.record_bytes = 40U;
    refuse(&config);
    config.record_bytes = 0U;
    refuse(&config);
    config.record_bytes = 80U;
    refuse(&config);
    config.flash.read = NULL;
    refuse(&config);
    config.flash.write = NULL;
    refuse(&config);
    config.flash.erase = NULL;
    refuse(&config);
    config.flash.blank = NULL;
    refuse(&config);
}

static void check_model(uint32_t consumed)
{
    TEST_ASSERT_GREATER_OR_EQUAL_UINT32(consumed, ring.start);
    for (uint32_t i = ring.start; i < ring.next; i++)
    {
        uint8_t value = 0U;
        corely_status_t status = read_at(i, &value);

        if (model[i] != 0U)
        {
            TEST_ASSERT_EQUAL(CORELY_OK, status);
            TEST_ASSERT_EQUAL_UINT8(model[i], value);
        }
    }
}

static void test_power_lost_at_any_moment_costs_only_what_was_being_written(void)
{
    uint32_t consumed = 0U;
    uint32_t last_kept = 0U;

    for (uint32_t round = 0U; round < ROUNDS; round++)
    {
        flash_cut_in = any(9000U);
        while (!flash_off)
        {
            uint32_t index = ring.next;
            uint8_t value = (any(3U) == 0U) ? 0xFFU : (uint8_t)(1U + any(255U));

            TEST_ASSERT_LESS_THAN_UINT32(MODEL_MAX, index);
            if (any(50U) == 0U)
            {
                uint32_t before = ring.start + any((ring.next - ring.start) + 1U);
                if (corely_ring_consume(&ring, before) == CORELY_OK)
                {
                    consumed = (before > consumed) ? before : consumed;
                }
            }
            else if (append(value) == CORELY_OK)
            {
                model[index] = value;
                last_kept = index;
            }
            else
            {
            }
        }
        reopen();
        TEST_ASSERT_GREATER_THAN_UINT32(last_kept, ring.next);
        check_model(consumed);
    }
    TEST_ASSERT_GREATER_THAN_UINT32(3U * FLASH_SECTORS * SLOTS, ring.next);
}

static void put_mark(uint32_t index, uint32_t before)
{
    uint8_t work[4U + RECORD];
    uint8_t *record = &work[4];

    memset(work, 0xFF, sizeof(work));
    record[0] = 2U;
    for (size_t i = 0U; i < 4U; i++)
    {
        work[i] = (uint8_t)(index >> (8U * i));
        record[1U + i] = (uint8_t)(before >> (8U * i));
    }
    uint16_t crc = corely_crc16(work, sizeof(work) - 2U);
    record[RECORD - 2U] = (uint8_t)(crc & 0xFFU);
    record[RECORD - 1U] = (uint8_t)(crc >> 8U);
    size_t at = CORELY_RING_HEADER_BYTES + ((size_t)index * RECORD);
    memcpy(&flash_bytes[at], record, RECORD);
    flash_programmed[at / FLASH_BLOCK] = true;
    flash_programmed[(at / FLASH_BLOCK) + 1U] = true;
}

static void test_a_mark_past_its_own_place_is_ignored(void)
{
    const uint32_t places[] = {5U, 1000U, UINT32_MAX};
    uint8_t value = 0U;

    append_many(3U);
    TEST_ASSERT_EQUAL(CORELY_OK, corely_ring_consume(&ring, 1U));
    for (size_t i = 0U; i < (sizeof(places) / sizeof(places[0])); i++)
    {
        put_mark(4U, places[i]);
        reopen();
        TEST_ASSERT_EQUAL_UINT32(1U, ring.start);
        TEST_ASSERT_EQUAL(CORELY_OK, read_at(2U, &value));
        TEST_ASSERT_EQUAL_UINT8(2U, value);
    }
    put_mark(4U, 4U);
    reopen();
    TEST_ASSERT_EQUAL_UINT32(5U, ring.start);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_a_new_ring_is_empty);
    RUN_TEST(test_records_read_back_after_a_restart);
    RUN_TEST(test_a_full_sector_starts_the_next_after_a_restart);
    RUN_TEST(test_the_oldest_sector_goes_when_the_ring_is_full);
    RUN_TEST(test_every_sector_wears_the_same);
    RUN_TEST(test_what_is_consumed_stays_consumed);
    RUN_TEST(test_a_mark_past_its_own_place_is_ignored);
    RUN_TEST(test_consuming_nothing_writes_nothing_and_past_the_end_is_invalid);
    RUN_TEST(test_clear_forgets_every_record_and_goes_on_from_there);
    RUN_TEST(test_a_record_changed_in_flash_is_missing);
    RUN_TEST(test_failures_of_the_flash_come_back);
    RUN_TEST(test_a_ring_that_cannot_work_is_invalid);
    RUN_TEST(test_power_lost_at_any_moment_costs_only_what_was_being_written);
    return UNITY_END();
}
