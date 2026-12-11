#include "corely/port/ble.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "corely/status.h"

static bool ready;

corely_status_t corely_ble_init(const corely_ble_config_t *config)
{
    if ((config == NULL) || (config->name == NULL) || (config->callback == NULL))
    {
        return CORELY_E_INVALID;
    }
    if (ready)
    {
        return CORELY_E_STATE;
    }
    ready = true;
    return CORELY_OK;
}

corely_status_t corely_ble_advertise(uint8_t state)
{
    (void)state;
    return ready ? CORELY_OK : CORELY_E_STATE;
}

corely_status_t corely_ble_quiet(void)
{
    return ready ? CORELY_OK : CORELY_E_STATE;
}

const uint8_t *corely_ble_piece(uint8_t piece)
{
    (void)piece;
    return NULL;
}

void corely_ble_release(uint8_t piece)
{
    (void)piece;
}

size_t corely_ble_piece_max(void)
{
    return 0U;
}

corely_status_t corely_ble_indicate(const uint8_t *data, size_t length)
{
    (void)data;
    (void)length;
    return CORELY_E_NO_LINK;
}

corely_status_t corely_ble_disconnect(void)
{
    return CORELY_E_NO_LINK;
}
