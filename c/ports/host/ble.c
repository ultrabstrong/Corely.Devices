#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "corely/host/ble.h"
#include "corely/port/ble.h"
#include "corely/status.h"

static corely_ble_config_t config;
static uint8_t pieces[CORELY_BLE_PIECES][CORELY_BLE_PIECE_MAX];
static bool held[CORELY_BLE_PIECES];
static uint8_t sent[CORELY_HOST_BLE_SENT_MAX];
static size_t sent_length;
static size_t piece_max;
static uint8_t advertised;
static bool ready;
static bool advertising;
static bool connected;
static bool in_flight;

static void tell(const corely_ble_event_t *event)
{
    config.callback(config.context, event);
}

static void drop(corely_ble_reason_t reason)
{
    const corely_ble_event_t event = {.signal = CORELY_BLE_DISCONNECTED, .reason = reason};

    connected = false;
    in_flight = false;
    tell(&event);
}

void corely_host_ble_reset(void)
{
    memset(&config, 0, sizeof(config));
    memset(held, 0, sizeof(held));
    sent_length = 0U;
    piece_max = 0U;
    ready = false;
    advertising = false;
    connected = false;
    in_flight = false;
}

corely_status_t corely_host_ble_connect(size_t mtu)
{
    const corely_ble_event_t event = {.signal = CORELY_BLE_CONNECTED};

    if ((mtu < CORELY_BLE_MTU_MIN) || (!advertising) || connected)
    {
        return CORELY_E_STATE;
    }
    piece_max = mtu - CORELY_BLE_MTU_OVERHEAD;
    piece_max = (piece_max > CORELY_BLE_PIECE_MAX) ? CORELY_BLE_PIECE_MAX : piece_max;
    advertising = false;
    connected = true;
    tell(&event);
    return CORELY_OK;
}

corely_status_t corely_host_ble_write(const uint8_t *data, size_t length)
{
    if (!connected)
    {
        return CORELY_E_NO_LINK;
    }
    if ((data == NULL) || (length == 0U) || (length > piece_max))
    {
        return CORELY_E_TOO_LARGE;
    }
    for (uint8_t i = 0U; i < CORELY_BLE_PIECES; i++)
    {
        if (!held[i])
        {
            const corely_ble_event_t event = {
                .signal = CORELY_BLE_WRITTEN, .piece = i, .length = (uint8_t)length};
            held[i] = true;
            memcpy(pieces[i], data, length);
            tell(&event);
            return CORELY_OK;
        }
    }
    drop(CORELY_BLE_OVERRUN);
    return CORELY_E_FULL;
}

corely_status_t corely_host_ble_confirm(bool arrived)
{
    const corely_ble_event_t event = {.signal = arrived ? CORELY_BLE_SENT : CORELY_BLE_SEND_FAILED};

    if (!in_flight)
    {
        return CORELY_E_STATE;
    }
    in_flight = false;
    tell(&event);
    return CORELY_OK;
}

void corely_host_ble_leave(void)
{
    if (connected)
    {
        drop(CORELY_BLE_BY_PHONE);
    }
}

bool corely_host_ble_advertising(uint8_t *state)
{
    if (state != NULL)
    {
        *state = advertised;
    }
    return advertising;
}

size_t corely_host_ble_sent(const uint8_t **bytes)
{
    size_t length = sent_length;

    if (bytes != NULL)
    {
        *bytes = sent;
    }
    sent_length = 0U;
    return length;
}

corely_status_t corely_ble_init(const corely_ble_config_t *given)
{
    if ((given == NULL) || (given->name == NULL) || (given->callback == NULL))
    {
        return CORELY_E_INVALID;
    }
    config = *given;
    ready = true;
    return CORELY_OK;
}

corely_status_t corely_ble_advertise(uint8_t state)
{
    if ((!ready) || connected)
    {
        return CORELY_E_STATE;
    }
    advertised = state;
    advertising = true;
    return CORELY_OK;
}

corely_status_t corely_ble_quiet(void)
{
    if (!ready)
    {
        return CORELY_E_STATE;
    }
    advertising = false;
    return CORELY_OK;
}

const uint8_t *corely_ble_piece(uint8_t piece)
{
    return ((piece < CORELY_BLE_PIECES) && held[piece]) ? pieces[piece] : NULL;
}

void corely_ble_release(uint8_t piece)
{
    if (piece < CORELY_BLE_PIECES)
    {
        held[piece] = false;
    }
}

size_t corely_ble_piece_max(void)
{
    return connected ? piece_max : 0U;
}

corely_status_t corely_ble_indicate(const uint8_t *data, size_t length)
{
    if (!connected)
    {
        return CORELY_E_NO_LINK;
    }
    if ((data == NULL) || (length == 0U))
    {
        return CORELY_E_INVALID;
    }
    if ((length > piece_max) || (length > (sizeof(sent) - sent_length)))
    {
        return CORELY_E_TOO_LARGE;
    }
    if (in_flight)
    {
        return CORELY_E_FULL;
    }
    memcpy(&sent[sent_length], data, length);
    sent_length += length;
    in_flight = true;
    return CORELY_OK;
}

corely_status_t corely_ble_disconnect(void)
{
    if (!connected)
    {
        return CORELY_E_NO_LINK;
    }
    drop(CORELY_BLE_BY_US);
    return CORELY_OK;
}
