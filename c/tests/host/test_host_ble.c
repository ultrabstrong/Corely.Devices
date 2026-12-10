#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "corely/host/ble.h"
#include "corely/port/ble.h"
#include "corely/status.h"
#include "unity.h"

static corely_ble_event_t last;
static unsigned events;
static uint8_t data[300];
static int token;

static void hear(void *context, const corely_ble_event_t *event)
{
    TEST_ASSERT_EQUAL_PTR(&token, context);
    last = *event;
    events++;
}

void setUp(void)
{
    const corely_ble_config_t config = {"Device 00a7", hear, &token};

    corely_host_ble_reset();
    events = 0U;
    for (size_t i = 0U; i < sizeof(data); i++)
    {
        data[i] = (uint8_t)i;
    }
    TEST_ASSERT_EQUAL(CORELY_OK, corely_ble_init(&config));
}

void tearDown(void)
{
}

static void connect(size_t mtu)
{
    TEST_ASSERT_EQUAL(CORELY_OK, corely_ble_advertise(2U));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_host_ble_connect(mtu));
    TEST_ASSERT_EQUAL(CORELY_BLE_CONNECTED, last.signal);
}

static void test_one_phone_connects_to_an_advertising_board(void)
{
    uint8_t state = 0U;

    TEST_ASSERT_EQUAL(CORELY_E_STATE, corely_host_ble_connect(247U));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_ble_advertise(2U));
    TEST_ASSERT_TRUE(corely_host_ble_advertising(&state));
    TEST_ASSERT_EQUAL_UINT8(2U, state);
    TEST_ASSERT_EQUAL(CORELY_OK, corely_ble_quiet());
    TEST_ASSERT_EQUAL(CORELY_E_STATE, corely_host_ble_connect(247U));
    connect(247U);
    TEST_ASSERT_FALSE(corely_host_ble_advertising(NULL));
    TEST_ASSERT_EQUAL(CORELY_E_STATE, corely_host_ble_connect(247U));
    TEST_ASSERT_EQUAL(CORELY_E_STATE, corely_ble_advertise(2U));
}

static void test_a_piece_is_what_the_phone_agreed_to_and_never_over_244_bytes(void)
{
    TEST_ASSERT_EQUAL_size_t(0U, corely_ble_piece_max());
    connect(517U);
    TEST_ASSERT_EQUAL_size_t(CORELY_BLE_PIECE_MAX, corely_ble_piece_max());
    TEST_ASSERT_EQUAL(CORELY_E_TOO_LARGE, corely_ble_indicate(data, CORELY_BLE_PIECE_MAX + 1U));
    TEST_ASSERT_EQUAL(CORELY_E_TOO_LARGE, corely_host_ble_write(data, CORELY_BLE_PIECE_MAX + 1U));
    corely_host_ble_leave();
    connect(CORELY_BLE_MTU_MIN);
    TEST_ASSERT_EQUAL_size_t(20U, corely_ble_piece_max());
    TEST_ASSERT_EQUAL(CORELY_E_TOO_LARGE, corely_ble_indicate(data, 21U));
    corely_host_ble_leave();
    TEST_ASSERT_EQUAL(CORELY_OK, corely_ble_advertise(1U));
    TEST_ASSERT_EQUAL(CORELY_E_STATE, corely_host_ble_connect(CORELY_BLE_MTU_MIN - 1U));
}

static void test_one_indication_is_in_flight_at_a_time(void)
{
    const uint8_t *sent = NULL;

    connect(247U);
    TEST_ASSERT_EQUAL(CORELY_OK, corely_ble_indicate(data, 100U));
    TEST_ASSERT_EQUAL(CORELY_E_FULL, corely_ble_indicate(data, 1U));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_host_ble_confirm(true));
    TEST_ASSERT_EQUAL(CORELY_BLE_SENT, last.signal);
    TEST_ASSERT_EQUAL(CORELY_OK, corely_ble_indicate(&data[100], 50U));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_host_ble_confirm(false));
    TEST_ASSERT_EQUAL(CORELY_BLE_SEND_FAILED, last.signal);
    TEST_ASSERT_EQUAL(CORELY_E_STATE, corely_host_ble_confirm(true));
    TEST_ASSERT_EQUAL_size_t(150U, corely_host_ble_sent(&sent));
    TEST_ASSERT_EQUAL_MEMORY(data, sent, 150U);
    TEST_ASSERT_EQUAL_size_t(0U, corely_host_ble_sent(NULL));
}

static void test_a_ninth_write_nobody_took_ends_the_connection(void)
{
    connect(247U);
    for (uint8_t i = 0U; i < CORELY_BLE_PIECES; i++)
    {
        TEST_ASSERT_EQUAL(CORELY_OK, corely_host_ble_write(&data[i], 10U));
        TEST_ASSERT_EQUAL(CORELY_BLE_WRITTEN, last.signal);
        TEST_ASSERT_EQUAL_UINT8(10U, last.length);
        TEST_ASSERT_EQUAL_MEMORY(&data[i], corely_ble_piece(last.piece), 10U);
    }
    corely_ble_release(3U);
    TEST_ASSERT_NULL(corely_ble_piece(3U));
    TEST_ASSERT_NULL(corely_ble_piece(CORELY_BLE_PIECES));
    corely_ble_release(CORELY_BLE_PIECES);
    TEST_ASSERT_EQUAL(CORELY_OK, corely_host_ble_write(data, 10U));
    TEST_ASSERT_EQUAL_UINT8(3U, last.piece);
    TEST_ASSERT_EQUAL(CORELY_E_FULL, corely_host_ble_write(data, 10U));
    TEST_ASSERT_EQUAL(CORELY_BLE_DISCONNECTED, last.signal);
    TEST_ASSERT_EQUAL(CORELY_BLE_OVERRUN, last.reason);
}

static void test_either_side_may_end_the_connection(void)
{
    TEST_ASSERT_EQUAL(CORELY_E_NO_LINK, corely_ble_disconnect());
    TEST_ASSERT_EQUAL(CORELY_E_NO_LINK, corely_ble_indicate(data, 1U));
    TEST_ASSERT_EQUAL(CORELY_E_NO_LINK, corely_host_ble_write(data, 1U));
    corely_host_ble_leave();
    TEST_ASSERT_EQUAL_UINT(0U, events);
    connect(247U);
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_ble_indicate(NULL, 1U));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_ble_indicate(data, 1U));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_ble_disconnect());
    TEST_ASSERT_EQUAL(CORELY_BLE_BY_US, last.reason);
    TEST_ASSERT_EQUAL(CORELY_E_STATE, corely_host_ble_confirm(true));
    connect(247U);
    corely_host_ble_leave();
    TEST_ASSERT_EQUAL(CORELY_BLE_BY_PHONE, last.reason);
}

static void test_init_refuses_a_missing_part(void)
{
    corely_ble_config_t config = {"Device", hear, NULL};

    corely_host_ble_reset();
    TEST_ASSERT_EQUAL(CORELY_E_STATE, corely_ble_advertise(0U));
    TEST_ASSERT_EQUAL(CORELY_E_STATE, corely_ble_quiet());
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_ble_init(NULL));
    config.name = NULL;
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_ble_init(&config));
    config.name = "Device";
    config.callback = NULL;
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_ble_init(&config));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_one_phone_connects_to_an_advertising_board);
    RUN_TEST(test_a_piece_is_what_the_phone_agreed_to_and_never_over_244_bytes);
    RUN_TEST(test_one_indication_is_in_flight_at_a_time);
    RUN_TEST(test_a_ninth_write_nobody_took_ends_the_connection);
    RUN_TEST(test_either_side_may_end_the_connection);
    RUN_TEST(test_init_refuses_a_missing_part);
    return UNITY_END();
}
