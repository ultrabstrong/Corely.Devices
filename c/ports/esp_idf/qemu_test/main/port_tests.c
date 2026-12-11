#include "port_tests.h"

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "corely/port/device.h"
#include "corely/port/flash.h"
#include "corely/port/os.h"
#include "corely/port/ota.h"
#include "corely/port/rand.h"
#include "corely/port/sha256.h"
#include "corely/port/store.h"
#include "corely/ring.h"
#include "emulator_tests.h"
#include "unity.h"

#define STACK_BYTES 3072U
#define RECORD_BYTES 32U

static uint8_t stack[STACK_BYTES];
static corely_os_task_t task;
static volatile uint32_t runs;
static volatile uint32_t fired;

static void count_run(void *argument)
{
    (void)argument;
    runs = runs + 1U;
}

static void count_fire(void *argument)
{
    (void)argument;
    fired = fired + 1U;
}

static void a_store_value_is_read_back(void)
{
    const uint8_t value[] = {1U, 2U, 3U};
    uint8_t out[8] = {0};
    size_t length = 0U;

    TEST_ASSERT_EQUAL(CORELY_OK, corely_store_set("a", value, sizeof(value)));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_store_get("a", out, sizeof(out), &length));
    TEST_ASSERT_EQUAL(sizeof(value), length);
    TEST_ASSERT_EQUAL_MEMORY(value, out, sizeof(value));
}

static void a_store_value_is_replaced(void)
{
    const uint8_t first[] = {1U, 2U};
    const uint8_t second[] = {3U};
    uint8_t out[8] = {0};
    size_t length = 0U;

    TEST_ASSERT_EQUAL(CORELY_OK, corely_store_set("a", first, sizeof(first)));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_store_set("a", second, sizeof(second)));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_store_get("a", out, sizeof(out), &length));
    TEST_ASSERT_EQUAL(1, length);
    TEST_ASSERT_EQUAL_UINT8(3U, out[0]);
}

static void an_empty_store_value_is_kept(void)
{
    uint8_t out[4] = {0};
    size_t length = 9U;

    TEST_ASSERT_EQUAL(CORELY_OK, corely_store_set("empty", out, 0U));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_store_get("empty", out, sizeof(out), &length));
    TEST_ASSERT_EQUAL(0, length);
}

static void the_largest_store_value_is_kept(void)
{
    static uint8_t value[CORELY_STORE_VALUE_MAX + 1U];
    static uint8_t out[CORELY_STORE_VALUE_MAX];
    size_t length = 0U;

    memset(value, 0x5A, sizeof(value));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_store_set("big", value, CORELY_STORE_VALUE_MAX));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_store_get("big", out, sizeof(out), &length));
    TEST_ASSERT_EQUAL(CORELY_STORE_VALUE_MAX, length);
    TEST_ASSERT_EQUAL_MEMORY(value, out, sizeof(out));
    TEST_ASSERT_EQUAL(CORELY_E_TOO_LARGE, corely_store_set("big", value, sizeof(value)));
    TEST_ASSERT_EQUAL(CORELY_E_TOO_LARGE, corely_store_get("big", out, 4U, &length));
}

static void a_store_key_is_checked(void)
{
    uint8_t byte = 0U;
    size_t length = 0U;

    TEST_ASSERT_EQUAL(CORELY_OK, corely_store_set("fifteen_letters", &byte, 1U));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_store_set("sixteen__letters", &byte, 1U));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_store_set("", &byte, 1U));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_store_get(NULL, &byte, 1U, &length));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_store_erase(""));
}

static void an_erased_store_value_is_missing(void)
{
    uint8_t byte = 7U;
    size_t length = 0U;

    TEST_ASSERT_EQUAL(CORELY_OK, corely_store_set("a", &byte, 1U));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_store_erase("a"));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_store_erase("a"));
    TEST_ASSERT_EQUAL(CORELY_E_NOT_FOUND, corely_store_get("a", &byte, 1U, &length));
}

static void erasing_the_store_keeps_the_seed(void)
{
    uint8_t before[CORELY_DEVICE_SEED_BYTES];
    uint8_t after[CORELY_DEVICE_SEED_BYTES];
    uint8_t byte = 7U;
    size_t length = 0U;

    TEST_ASSERT_EQUAL(CORELY_OK, corely_device_seed(before));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_store_set("a", &byte, 1U));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_store_erase_all());
    TEST_ASSERT_EQUAL(CORELY_E_NOT_FOUND, corely_store_get("a", &byte, 1U, &length));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_device_seed(after));
    TEST_ASSERT_EQUAL_MEMORY(before, after, sizeof(before));
}

static void sha256_matches_the_standard(void)
{
    static const uint8_t expected[CORELY_SHA256_BYTES] = {
        0xBA, 0x78, 0x16, 0xBF, 0x8F, 0x01, 0xCF, 0xEA, 0x41, 0x41, 0x40,
        0xDE, 0x5D, 0xAE, 0x22, 0x23, 0xB0, 0x03, 0x61, 0xA3, 0x96, 0x17,
        0x7A, 0x9C, 0xB4, 0x10, 0xFF, 0x61, 0xF2, 0x00, 0x15, 0xAD};
    static corely_sha256_t context;
    uint8_t digest[CORELY_SHA256_BYTES];

    TEST_ASSERT_EQUAL(CORELY_OK, corely_sha256_start(&context));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_sha256_update(&context, (const uint8_t *)"a", 1U));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_sha256_update(&context, NULL, 0U));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_sha256_update(&context, (const uint8_t *)"bc", 2U));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_sha256_finish(&context, digest));
    TEST_ASSERT_EQUAL_MEMORY(expected, digest, sizeof(digest));
}

static void random_bytes_differ(void)
{
    uint8_t first[16] = {0};
    uint8_t second[16] = {0};

    TEST_ASSERT_EQUAL(CORELY_OK, corely_rand_fill(first, sizeof(first)));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_rand_fill(second, sizeof(second)));
    TEST_ASSERT_TRUE(memcmp(first, second, sizeof(first)) != 0);
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_rand_fill(NULL, 1U));
}

static void the_factory_data_is_checked(void)
{
    uint8_t out[26];

    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_device_factory(out, 26U));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_device_factory(out, 0U));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_device_factory(NULL, 4U));
}

static void the_chip_describes_itself(void)
{
    uint8_t mac[CORELY_DEVICE_MAC_BYTES];

    TEST_ASSERT_EQUAL_STRING("esp32c3", corely_device_chip());
    TEST_ASSERT_EQUAL(CORELY_OK, corely_device_mac(mac));
    TEST_ASSERT_GREATER_THAN_UINT32(0U, corely_device_heap_low());
}

static void a_partition_holds_a_ring(void)
{
    corely_ring_config_t config = {.record_bytes = RECORD_BYTES, .boot = 1U};
    static corely_ring_t ring;
    uint8_t payload[CORELY_RING_PAYLOAD_MAX];
    uint8_t out[CORELY_RING_PAYLOAD_MAX] = {0};

    TEST_ASSERT_EQUAL(CORELY_OK, corely_flash_open("held", &config.flash, &config.sectors));
    TEST_ASSERT_EQUAL(8, config.sectors);
    TEST_ASSERT_EQUAL(CORELY_OK, corely_ring_open(&ring, &config));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_ring_clear(&ring));
    memset(payload, 0xA5, sizeof(payload));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_ring_append(&ring, payload));
    memset(&ring, 0, sizeof(ring));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_ring_open(&ring, &config));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_ring_read(&ring, ring.next - 1U, out));
    TEST_ASSERT_EQUAL_MEMORY(payload, out, corely_ring_payload(&ring));
}

static void flash_refuses_a_second_write(void)
{
    corely_ring_flash_t flash;
    uint32_t sectors = 0U;
    const uint8_t data[16] = {1U, 2U, 3U};
    bool blank = false;

    TEST_ASSERT_EQUAL(CORELY_OK, corely_flash_open("log", &flash, &sectors));
    TEST_ASSERT_EQUAL(56, sectors);
    TEST_ASSERT_EQUAL(CORELY_OK, flash.erase(flash.context, 0U));
    TEST_ASSERT_EQUAL(CORELY_OK, flash.blank(flash.context, 0U, &blank, 4096U));
    TEST_ASSERT_TRUE(blank);
    TEST_ASSERT_EQUAL(CORELY_OK, flash.write(flash.context, 0U, data, sizeof(data)));
    TEST_ASSERT_EQUAL(CORELY_E_STATE, flash.write(flash.context, 0U, data, sizeof(data)));
    TEST_ASSERT_EQUAL(CORELY_OK, flash.blank(flash.context, 0U, &blank, 4096U));
    TEST_ASSERT_FALSE(blank);
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, flash.erase(flash.context, sectors * 4096U));
}

static void an_unknown_partition_is_not_found(void)
{
    corely_ring_flash_t flash;
    uint32_t sectors = 0U;

    TEST_ASSERT_EQUAL(CORELY_E_NOT_FOUND, corely_flash_open("nowhere", &flash, &sectors));
}

static void a_queue_holds_its_length(void)
{
    static corely_os_queue_t queue;
    static uint8_t storage[2U * sizeof(uint32_t)];
    uint32_t item = 1U;

    TEST_ASSERT_EQUAL(CORELY_OK, corely_os_queue_init(&queue, storage, sizeof(item), 2U));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_os_queue_send(&queue, &item));
    item = 2U;
    TEST_ASSERT_EQUAL(CORELY_OK, corely_os_queue_send(&queue, &item));
    TEST_ASSERT_EQUAL(CORELY_E_FULL, corely_os_queue_send(&queue, &item));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_os_queue_receive(&queue, &item));
    TEST_ASSERT_EQUAL(1, item);
    TEST_ASSERT_EQUAL(CORELY_OK, corely_os_queue_receive(&queue, &item));
    TEST_ASSERT_EQUAL(2, item);
    TEST_ASSERT_EQUAL(CORELY_E_NOT_FOUND, corely_os_queue_receive(&queue, &item));
}

static void a_task_runs_once_a_wake(void)
{
    const corely_os_task_config_t config = {.name = "counted",
                                            .priority = 4U,
                                            .stack = stack,
                                            .stack_bytes = sizeof(stack),
                                            .entry = count_run};

    TEST_ASSERT_EQUAL(CORELY_OK, corely_os_task_start(&task, &config));
    corely_os_delay_ms(20U);
    TEST_ASSERT_EQUAL(1, runs);
    TEST_ASSERT_EQUAL(CORELY_OK, corely_os_task_wake(&task));
    corely_os_delay_ms(20U);
    TEST_ASSERT_EQUAL(2, runs);
}

static void a_task_is_checked(void)
{
    corely_os_task_config_t config = {.name = "wrong",
                                      .priority = 15U,
                                      .stack = stack,
                                      .stack_bytes = sizeof(stack),
                                      .entry = count_run};
    static corely_os_task_t other;

    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_os_task_start(&other, &config));
    config.priority = 4U;
    config.stack_bytes = 64U;
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_os_task_start(&other, &config));
    config.stack_bytes = sizeof(stack);
    config.stack = NULL;
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_os_task_start(&other, &config));
}

static void a_timer_fires_after_its_delay_then_each_period(void)
{
    static corely_os_timer_t timer;

    fired = 0U;
    TEST_ASSERT_EQUAL(CORELY_OK, corely_os_timer_init(&timer, count_fire, NULL));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_os_timer_start(&timer, 50U, 20U));
    corely_os_delay_ms(10U);
    TEST_ASSERT_EQUAL(0, fired);
    corely_os_delay_ms(200U);
    TEST_ASSERT_GREATER_OR_EQUAL_UINT32(3U, fired);
    TEST_ASSERT_EQUAL(CORELY_OK, corely_os_timer_stop(&timer));
    corely_os_delay_ms(30U);
    uint32_t stopped = fired;
    corely_os_delay_ms(100U);
    TEST_ASSERT_EQUAL(stopped, fired);
}

static void time_passes(void)
{
    uint32_t before = corely_now_ms();

    corely_os_delay_ms(50U);
    TEST_ASSERT_GREATER_OR_EQUAL_UINT32(50U, corely_now_ms() - before);
}

static void an_update_is_checked_before_it_starts(void)
{
    uint8_t byte = 0U;

    TEST_ASSERT_EQUAL(1664U * 1024U, corely_ota_slot_bytes());
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_ota_begin(0U));
    TEST_ASSERT_EQUAL(CORELY_E_TOO_LARGE, corely_ota_begin(corely_ota_slot_bytes() + 1U));
    TEST_ASSERT_EQUAL(CORELY_E_STATE, corely_ota_write(&byte, 1U));
    TEST_ASSERT_EQUAL(CORELY_E_STATE, corely_ota_finish());
    TEST_ASSERT_EQUAL(CORELY_E_STATE, corely_ota_try("never"));
    TEST_ASSERT_EQUAL(CORELY_E_STATE, corely_ota_confirm());
}

static void an_update_takes_only_its_own_size(void)
{
    uint8_t start[32] = {0xE9U};
    uint8_t out[16] = {0};

    TEST_ASSERT_EQUAL(CORELY_OK, corely_ota_begin(sizeof(start)));
    TEST_ASSERT_EQUAL(CORELY_E_TOO_LARGE, corely_ota_write(start, sizeof(start) + 1U));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_ota_write(start, 20U));
    TEST_ASSERT_EQUAL(CORELY_E_STATE, corely_ota_finish());
    TEST_ASSERT_EQUAL(CORELY_OK, corely_ota_read(0U, out, sizeof(out)));
    TEST_ASSERT_EQUAL_MEMORY(start, out, sizeof(out));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_ota_read(4U, out, sizeof(out)));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_ota_write(&start[20], 12U));
    TEST_ASSERT_EQUAL(CORELY_E_REFUSED, corely_ota_finish());
    TEST_ASSERT_EQUAL(CORELY_E_STATE, corely_ota_try("never"));
}

int run_port_tests(void)
{
    UNITY_BEGIN();
    RUN_TEST(a_store_value_is_read_back);
    RUN_TEST(a_store_value_is_replaced);
    RUN_TEST(an_empty_store_value_is_kept);
    RUN_TEST(the_largest_store_value_is_kept);
    RUN_TEST(a_store_key_is_checked);
    RUN_TEST(an_erased_store_value_is_missing);
    RUN_TEST(erasing_the_store_keeps_the_seed);
    RUN_TEST(sha256_matches_the_standard);
    RUN_TEST(random_bytes_differ);
    RUN_TEST(the_factory_data_is_checked);
    RUN_TEST(the_chip_describes_itself);
    RUN_TEST(a_partition_holds_a_ring);
    RUN_TEST(flash_refuses_a_second_write);
    RUN_TEST(an_unknown_partition_is_not_found);
    RUN_TEST(a_queue_holds_its_length);
    RUN_TEST(a_task_runs_once_a_wake);
    RUN_TEST(a_task_is_checked);
    RUN_TEST(a_timer_fires_after_its_delay_then_each_period);
    RUN_TEST(time_passes);
    RUN_TEST(an_update_is_checked_before_it_starts);
    RUN_TEST(an_update_takes_only_its_own_size);
    run_emulator_tests();
    return UNITY_END();
}
