#ifndef CORELY_PORT_BLE_H
#define CORELY_PORT_BLE_H

#include <stddef.h>
#include <stdint.h>

#include "corely/status.h"

#define CORELY_BLE_PIECE_MAX 244U
#define CORELY_BLE_PIECES 8U
#define CORELY_BLE_MTU_MIN 23U
#define CORELY_BLE_MTU_OVERHEAD 3U

typedef enum
{
    CORELY_BLE_CONNECTED,
    CORELY_BLE_DISCONNECTED,
    CORELY_BLE_WRITTEN,
    CORELY_BLE_SENT,
    CORELY_BLE_SEND_FAILED
} corely_ble_signal_t;

typedef enum
{
    CORELY_BLE_BY_PHONE,
    CORELY_BLE_BY_US,
    CORELY_BLE_OVERRUN
} corely_ble_reason_t;

typedef struct
{
    corely_ble_signal_t signal;
    corely_ble_reason_t reason;
    uint8_t piece;
    uint8_t length;
} corely_ble_event_t;

typedef void (*corely_ble_callback_t)(void *context, const corely_ble_event_t *event);

typedef struct
{
    const char *name;
    corely_ble_callback_t callback;
    void *context;
} corely_ble_config_t;

CORELY_MUST_CHECK corely_status_t corely_ble_init(const corely_ble_config_t *config);

CORELY_MUST_CHECK corely_status_t corely_ble_advertise(uint8_t state);

CORELY_MUST_CHECK corely_status_t corely_ble_quiet(void);

const uint8_t *corely_ble_piece(uint8_t piece);

void corely_ble_release(uint8_t piece);

size_t corely_ble_piece_max(void);

CORELY_MUST_CHECK corely_status_t corely_ble_indicate(const uint8_t *data, size_t length);

CORELY_MUST_CHECK corely_status_t corely_ble_disconnect(void);

#endif
