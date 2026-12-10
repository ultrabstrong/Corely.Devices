#include "corely/port/ble.h"

#include <stdatomic.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "ble/att_db_util.h"
#include "ble/att_server.h"
#include "ble/sm.h"
#include "bluetooth_data_types.h"
#include "btstack_event.h"
#include "btstack_util.h"
#include "corely/pico/radio.h"
#include "corely/status.h"
#include "gap.h"
#include "hci.h"
#include "l2cap.h"
#include "pico/async_context.h"
#include "pico/cyw43_arch.h"

#define UUID_BYTES 16U
#define ADVERT_MAX 31U
#define NAME_MAX (ADVERT_MAX - 2U)
#define ADVERT_INTERVAL 400U
#define ALL_CHANNELS 0x07U
#define NO_COMPANY 0xFFU
#define VISIBLE_LE_ONLY 0x06U
#define UUID_AT 5U
#define MAKER_AT (UUID_AT + UUID_BYTES)
#define STATE_AT (MAKER_AT + 4U)
#define ADVERT_BYTES (STATE_AT + 1U)
#define INDICATING 0x0002U
#define SWITCH_BYTES 2U

static const uint8_t service_uuid[UUID_BYTES] = {0x6E, 0x40, 0x00, 0x01, 0xB5, 0xA3, 0xF3, 0x93,
                                                 0xE0, 0xA9, 0xE5, 0x0E, 0x24, 0xDC, 0xCA, 0x9E};
static const uint8_t write_uuid[UUID_BYTES] = {0x6E, 0x40, 0x00, 0x02, 0xB5, 0xA3, 0xF3, 0x93,
                                               0xE0, 0xA9, 0xE5, 0x0E, 0x24, 0xDC, 0xCA, 0x9E};
static const uint8_t send_uuid[UUID_BYTES] = {0x6E, 0x40, 0x00, 0x03, 0xB5, 0xA3, 0xF3, 0x93,
                                              0xE0, 0xA9, 0xE5, 0x0E, 0x24, 0xDC, 0xCA, 0x9E};

static corely_ble_config_t config;
static uint8_t pieces[CORELY_BLE_PIECES][CORELY_BLE_PIECE_MAX];
static atomic_bool held[CORELY_BLE_PIECES];
static uint8_t sending[CORELY_BLE_PIECE_MAX];
static size_t sending_length;
static uint8_t advert[ADVERT_BYTES] = {
    2U,
    BLUETOOTH_DATA_TYPE_FLAGS,
    VISIBLE_LE_ONLY,
    UUID_BYTES + 1U,
    BLUETOOTH_DATA_TYPE_COMPLETE_LIST_OF_128_BIT_SERVICE_CLASS_UUIDS,
    [MAKER_AT] = 4U,
    BLUETOOTH_DATA_TYPE_MANUFACTURER_SPECIFIC_DATA,
    NO_COMPANY,
    NO_COMPANY,
};
static uint8_t answer[ADVERT_MAX];
static btstack_packet_callback_registration_t hci_listener;
static btstack_context_callback_registration_t send_request;
static hci_con_handle_t phone = HCI_CON_HANDLE_INVALID;
static corely_ble_reason_t why;
static uint16_t write_handle;
static uint16_t send_handle;
static uint16_t subscribed;
static bool ready;
static bool working;
static bool wanted;
static bool in_flight;

static void lock(void)
{
    async_context_acquire_lock_blocking(cyw43_arch_async_context());
}

static void unlock(void)
{
    async_context_release_lock(cyw43_arch_async_context());
}

static bool connected(void)
{
    return phone != HCI_CON_HANDLE_INVALID;
}

static void tell(corely_ble_signal_t signal)
{
    const corely_ble_event_t event = {.signal = signal};

    config.callback(config.context, &event);
}

static void tell_written(uint8_t piece, uint8_t length)
{
    const corely_ble_event_t event = {
        .signal = CORELY_BLE_WRITTEN, .piece = piece, .length = length};

    config.callback(config.context, &event);
}

static void apply_advertising(void)
{
    if (working)
    {
        gap_advertisements_enable((wanted && !connected()) ? 1 : 0);
    }
}

static void met(hci_con_handle_t handle)
{
    phone = handle;
    why = CORELY_BLE_BY_PHONE;
    subscribed = 0U;
    in_flight = false;
    wanted = false;
    apply_advertising();
    tell(CORELY_BLE_CONNECTED);
}

static void lost(void)
{
    const corely_ble_event_t event = {.signal = CORELY_BLE_DISCONNECTED, .reason = why};

    phone = HCI_CON_HANDLE_INVALID;
    in_flight = false;
    config.callback(config.context, &event);
}

static void confirmed(uint8_t status)
{
    if (in_flight)
    {
        in_flight = false;
        tell((status == ERROR_CODE_SUCCESS) ? CORELY_BLE_SENT : CORELY_BLE_SEND_FAILED);
    }
}

static void on_att(uint8_t type, uint16_t channel, uint8_t *packet, uint16_t size)
{
    (void)channel;
    (void)size;
    if (type != HCI_EVENT_PACKET)
    {
        return;
    }
    switch (hci_event_packet_get_type(packet))
    {
        case ATT_EVENT_CONNECTED:
            met(att_event_connected_get_handle(packet));
            break;
        case ATT_EVENT_DISCONNECTED:
            lost();
            break;
        case ATT_EVENT_HANDLE_VALUE_INDICATION_COMPLETE:
            confirmed(att_event_handle_value_indication_complete_get_status(packet));
            break;
        default:
            break;
    }
}

static void on_hci(uint8_t type, uint16_t channel, uint8_t *packet, uint16_t size)
{
    (void)channel;
    (void)size;
    if ((type == HCI_EVENT_PACKET) && (hci_event_packet_get_type(packet) == BTSTACK_EVENT_STATE))
    {
        working = btstack_event_state_get_state(packet) == HCI_STATE_WORKING;
        apply_advertising();
    }
}

static void hang_up(corely_ble_reason_t reason)
{
    why = reason;
    (void)gap_disconnect(phone);
}

static int keep_piece(const uint8_t *data, uint16_t length)
{
    if ((length == 0U) || (length > CORELY_BLE_PIECE_MAX))
    {
        return ATT_ERROR_INVALID_ATTRIBUTE_VALUE_LENGTH;
    }
    for (uint8_t i = 0U; i < CORELY_BLE_PIECES; i++)
    {
        if (!atomic_load(&held[i]))
        {
            memcpy(pieces[i], data, length);
            atomic_store(&held[i], true);
            tell_written(i, (uint8_t)length);
            return 0;
        }
    }
    hang_up(CORELY_BLE_OVERRUN);
    return ATT_ERROR_INSUFFICIENT_RESOURCES;
}

static int on_write(hci_con_handle_t handle, uint16_t attribute, uint16_t mode, uint16_t offset,
                    uint8_t *data, uint16_t length)
{
    (void)handle;
    (void)offset;
    if (mode != ATT_TRANSACTION_MODE_NONE)
    {
        return (mode == ATT_TRANSACTION_MODE_ACTIVE) ? ATT_ERROR_PREPARE_QUEUE_FULL : 0;
    }
    if (attribute == write_handle)
    {
        return keep_piece(data, length);
    }
    if ((attribute == (send_handle + 1U)) && (length == SWITCH_BYTES))
    {
        subscribed = little_endian_read_16(data, 0);
    }
    return 0;
}

static uint16_t on_read(hci_con_handle_t handle, uint16_t attribute, uint16_t offset, uint8_t *out,
                        uint16_t length)
{
    uint8_t value[SWITCH_BYTES];

    (void)handle;
    if (attribute != (send_handle + 1U))
    {
        return 0U;
    }
    little_endian_store_16(value, 0U, subscribed);
    return att_read_callback_handle_blob(value, sizeof(value), offset, out, length);
}

static void send_now(void *context)
{
    (void)context;
    if (in_flight && (att_server_indicate(phone, send_handle, sending, (uint16_t)sending_length) !=
                      ERROR_CODE_SUCCESS))
    {
        confirmed(ERROR_CODE_UNSPECIFIED_ERROR);
    }
}

static void add_service(void)
{
    att_db_util_init();
    (void)att_db_util_add_service_uuid128(service_uuid);
    write_handle = att_db_util_add_characteristic_uuid128(
        write_uuid, ATT_PROPERTY_WRITE | ATT_PROPERTY_DYNAMIC, ATT_SECURITY_NONE, ATT_SECURITY_NONE,
        NULL, 0U);
    send_handle = att_db_util_add_characteristic_uuid128(
        send_uuid, ATT_PROPERTY_INDICATE | ATT_PROPERTY_DYNAMIC, ATT_SECURITY_NONE,
        ATT_SECURITY_NONE, NULL, 0U);
    att_server_init(att_db_util_get_address(), on_read, on_write);
    att_server_register_packet_handler(on_att);
}

static void set_advertising(size_t name_length)
{
    bd_addr_t nobody = {0};

    reverse_128(service_uuid, &advert[UUID_AT]);
    answer[0] = (uint8_t)(name_length + 1U);
    answer[1] = BLUETOOTH_DATA_TYPE_COMPLETE_LOCAL_NAME;
    memcpy(&answer[2], config.name, name_length);
    gap_advertisements_set_params(ADVERT_INTERVAL, ADVERT_INTERVAL, 0U, 0U, nobody, ALL_CHANNELS,
                                  0U);
    gap_advertisements_set_data(sizeof(advert), advert);
    gap_scan_response_set_data((uint8_t)(name_length + 2U), answer);
}

static corely_status_t start(void)
{
    l2cap_init();
    l2cap_set_max_le_mtu(CORELY_BLE_PIECE_MAX + CORELY_BLE_MTU_OVERHEAD);
    sm_init();
    sm_set_accepted_stk_generation_methods(0U);
    add_service();
    set_advertising(strlen(config.name));
    hci_listener.callback = on_hci;
    hci_add_event_handler(&hci_listener);
    return (hci_power_control(HCI_POWER_ON) == 0) ? CORELY_OK : CORELY_E_IO;
}

corely_status_t corely_ble_init(const corely_ble_config_t *given)
{
    if ((given == NULL) || (given->name == NULL) || (given->callback == NULL) ||
        (strlen(given->name) > NAME_MAX))
    {
        return CORELY_E_INVALID;
    }
    if (!corely_pico_radio_ready() || ready)
    {
        return CORELY_E_STATE;
    }
    config = *given;
    lock();
    corely_status_t status = start();
    unlock();
    ready = status == CORELY_OK;
    return status;
}

corely_status_t corely_ble_advertise(uint8_t state)
{
    if (!ready)
    {
        return CORELY_E_STATE;
    }
    lock();
    bool free = !connected();
    if (free)
    {
        advert[STATE_AT] = state;
        gap_advertisements_set_data(sizeof(advert), advert);
        wanted = true;
        apply_advertising();
    }
    unlock();
    return free ? CORELY_OK : CORELY_E_STATE;
}

corely_status_t corely_ble_quiet(void)
{
    if (!ready)
    {
        return CORELY_E_STATE;
    }
    lock();
    wanted = false;
    apply_advertising();
    unlock();
    return CORELY_OK;
}

const uint8_t *corely_ble_piece(uint8_t piece)
{
    return ((piece < CORELY_BLE_PIECES) && atomic_load(&held[piece])) ? pieces[piece] : NULL;
}

void corely_ble_release(uint8_t piece)
{
    if (piece < CORELY_BLE_PIECES)
    {
        atomic_store(&held[piece], false);
    }
}

static size_t piece_max(void)
{
    uint16_t mtu = connected() ? att_server_get_mtu(phone) : 0U;
    size_t most = (mtu > CORELY_BLE_MTU_OVERHEAD) ? ((size_t)mtu - CORELY_BLE_MTU_OVERHEAD) : 0U;

    return (most < CORELY_BLE_PIECE_MAX) ? most : CORELY_BLE_PIECE_MAX;
}

size_t corely_ble_piece_max(void)
{
    if (!ready)
    {
        return 0U;
    }
    lock();
    size_t most = piece_max();
    unlock();
    return most;
}

static corely_status_t indicate(const uint8_t *data, size_t length)
{
    if (!connected())
    {
        return CORELY_E_NO_LINK;
    }
    if (length > piece_max())
    {
        return CORELY_E_TOO_LARGE;
    }
    if ((subscribed & INDICATING) == 0U)
    {
        return CORELY_E_STATE;
    }
    if (in_flight)
    {
        return CORELY_E_FULL;
    }
    memcpy(sending, data, length);
    sending_length = length;
    in_flight = true;
    send_request.callback = send_now;
    if (att_server_request_to_send_indication(&send_request, phone) != ERROR_CODE_SUCCESS)
    {
        in_flight = false;
        return CORELY_E_IO;
    }
    return CORELY_OK;
}

corely_status_t corely_ble_indicate(const uint8_t *data, size_t length)
{
    if ((data == NULL) || (length == 0U))
    {
        return CORELY_E_INVALID;
    }
    if (!ready)
    {
        return CORELY_E_NO_LINK;
    }
    lock();
    corely_status_t status = indicate(data, length);
    unlock();
    return status;
}

corely_status_t corely_ble_disconnect(void)
{
    if (!ready)
    {
        return CORELY_E_NO_LINK;
    }
    lock();
    bool linked = connected();
    if (linked)
    {
        hang_up(CORELY_BLE_BY_US);
    }
    unlock();
    return linked ? CORELY_OK : CORELY_E_NO_LINK;
}
