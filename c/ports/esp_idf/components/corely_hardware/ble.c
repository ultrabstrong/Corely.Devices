#include "corely/port/ble.h"

#include <stdatomic.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "corely/status.h"
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "host/ble_gap.h"
#include "host/ble_hs.h"
#include "host/util/util.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"
#include "sleep.h"

#define UUID_BYTES 16U
#define ADVERT_MAX 31U
#define NAME_LETTERS (ADVERT_MAX - 2U)
#define ADVERT_INTERVAL 400U
#define NO_COMPANY 0xFFU
#define VISIBLE_LE_ONLY (BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP)
#define UUID_AT 5U
#define MAKER_AT (UUID_AT + UUID_BYTES)
#define STATE_AT (MAKER_AT + 4U)
#define ADVERT_BYTES (STATE_AT + 1U)

#define UART_UUID(which)                                                                           \
    0x9E, 0xCA, 0xDC, 0x24, 0x0E, 0xE5, 0xA9, 0xE0, 0x93, 0xF3, 0xA3, 0xB5, which, 0x00, 0x40, 0x6E

static int on_access(uint16_t handle, uint16_t attribute, struct ble_gatt_access_ctxt *access,
                     void *context);

static const ble_uuid128_t service_uuid = BLE_UUID128_INIT(UART_UUID(0x01));
static const ble_uuid128_t write_uuid = BLE_UUID128_INIT(UART_UUID(0x02));
static const ble_uuid128_t send_uuid = BLE_UUID128_INIT(UART_UUID(0x03));

static uint16_t write_handle;
static uint16_t send_handle;

static const struct ble_gatt_chr_def characteristics[] = {
    {.uuid = &write_uuid.u,
     .access_cb = on_access,
     .flags = BLE_GATT_CHR_F_WRITE,
     .val_handle = &write_handle},
    {.uuid = &send_uuid.u,
     .access_cb = on_access,
     .flags = BLE_GATT_CHR_F_INDICATE,
     .val_handle = &send_handle},
    {0},
};

static const struct ble_gatt_svc_def services[] = {
    {.type = BLE_GATT_SVC_TYPE_PRIMARY,
     .uuid = &service_uuid.u,
     .characteristics = characteristics},
    {0},
};

static StaticSemaphore_t mutex_storage;
static SemaphoreHandle_t mutex;
static corely_ble_config_t config;
static uint8_t pieces[CORELY_BLE_PIECES][CORELY_BLE_PIECE_MAX];
static atomic_bool held[CORELY_BLE_PIECES];
static uint8_t advert[ADVERT_BYTES] = {
    2U,
    BLE_HS_ADV_TYPE_FLAGS,
    VISIBLE_LE_ONLY,
    UUID_BYTES + 1U,
    BLE_HS_ADV_TYPE_COMP_UUIDS128,
    UART_UUID(0x01),
    4U,
    BLE_HS_ADV_TYPE_MFG_DATA,
    NO_COMPANY,
    NO_COMPANY,
};
static uint8_t answer[ADVERT_MAX];
static size_t answer_length;
static uint8_t own_address;
static uint16_t phone = BLE_HS_CONN_HANDLE_NONE;
static corely_ble_reason_t why;
static bool subscribed;
static bool ready;
static bool working;
static bool wanted;
static bool in_flight;

static int on_gap(struct ble_gap_event *event, void *context);

static void lock(void)
{
    (void)xSemaphoreTakeRecursive(mutex, portMAX_DELAY);
}

static void unlock(void)
{
    (void)xSemaphoreGiveRecursive(mutex);
}

static bool connected(void)
{
    return phone != BLE_HS_CONN_HANDLE_NONE;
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

static bool apply_advertising(void)
{
    const struct ble_gap_adv_params how = {
        .conn_mode = BLE_GAP_CONN_MODE_UND,
        .disc_mode = BLE_GAP_DISC_MODE_GEN,
        .itvl_min = ADVERT_INTERVAL,
        .itvl_max = ADVERT_INTERVAL,
    };

    if (!working)
    {
        return true;
    }
    if (ble_gap_adv_active() != 0)
    {
        (void)ble_gap_adv_stop();
    }
    if (!wanted || connected())
    {
        return true;
    }
    return (ble_gap_adv_set_data(advert, (int)sizeof(advert)) == 0) &&
           (ble_gap_adv_rsp_set_data(answer, (int)answer_length) == 0) &&
           (ble_gap_adv_start(own_address, NULL, BLE_HS_FOREVER, &how, on_gap, NULL) == 0);
}

static void met(uint16_t handle)
{
    phone = handle;
    why = CORELY_BLE_BY_PHONE;
    subscribed = false;
    in_flight = false;
    wanted = false;
    tell(CORELY_BLE_CONNECTED);
}

static void lost(void)
{
    const corely_ble_event_t event = {.signal = CORELY_BLE_DISCONNECTED, .reason = why};

    phone = BLE_HS_CONN_HANDLE_NONE;
    in_flight = false;
    config.callback(config.context, &event);
}

static void told(int status)
{
    if (in_flight && (status != 0))
    {
        in_flight = false;
        tell((status == BLE_HS_EDONE) ? CORELY_BLE_SENT : CORELY_BLE_SEND_FAILED);
    }
}

static void on_connect(const struct ble_gap_event *event)
{
    if (event->connect.status == 0)
    {
        met(event->connect.conn_handle);
    }
    else
    {
        (void)apply_advertising();
    }
}

static void handle(const struct ble_gap_event *event)
{
    switch (event->type)
    {
        case BLE_GAP_EVENT_CONNECT:
            on_connect(event);
            break;
        case BLE_GAP_EVENT_DISCONNECT:
            lost();
            break;
        case BLE_GAP_EVENT_ADV_COMPLETE:
            (void)apply_advertising();
            break;
        case BLE_GAP_EVENT_SUBSCRIBE:
            if (event->subscribe.attr_handle == send_handle)
            {
                subscribed = event->subscribe.cur_indicate != 0U;
            }
            break;
        case BLE_GAP_EVENT_NOTIFY_TX:
            told(event->notify_tx.status);
            break;
        default:
            break;
    }
}

static int on_gap(struct ble_gap_event *event, void *context)
{
    (void)context;
    lock();
    handle(event);
    unlock();
    return 0;
}

static void hang_up(corely_ble_reason_t reason)
{
    why = reason;
    (void)ble_gap_terminate(phone, BLE_ERR_REM_USER_CONN_TERM);
}

static int keep_piece(const struct os_mbuf *data)
{
    uint16_t length = OS_MBUF_PKTLEN(data);

    if ((length == 0U) || (length > CORELY_BLE_PIECE_MAX))
    {
        return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
    }
    for (uint8_t i = 0U; i < CORELY_BLE_PIECES; i++)
    {
        if (!atomic_load(&held[i]))
        {
            if (ble_hs_mbuf_to_flat(data, pieces[i], sizeof(pieces[i]), &length) != 0)
            {
                return BLE_ATT_ERR_UNLIKELY;
            }
            atomic_store(&held[i], true);
            tell_written(i, (uint8_t)length);
            return 0;
        }
    }
    hang_up(CORELY_BLE_OVERRUN);
    return BLE_ATT_ERR_INSUFFICIENT_RES;
}

static int on_access(uint16_t connection, uint16_t attribute, struct ble_gatt_access_ctxt *access,
                     void *context)
{
    (void)connection;
    (void)context;
    if ((attribute != write_handle) || (access->op != BLE_GATT_ACCESS_OP_WRITE_CHR))
    {
        return BLE_ATT_ERR_UNLIKELY;
    }
    lock();
    int result = keep_piece(access->om);
    unlock();
    return result;
}

static void on_sync(void)
{
    lock();
    working = (ble_hs_util_ensure_addr(0) == 0) && (ble_hs_id_infer_auto(0, &own_address) == 0);
    (void)apply_advertising();
    unlock();
}

static void on_reset(int reason)
{
    (void)reason;
    lock();
    working = false;
    unlock();
}

static void run_host(void *context)
{
    (void)context;
    nimble_port_run();
    nimble_port_freertos_deinit();
}

static void stop_radio(void)
{
    if (ready && (nimble_port_stop() == 0))
    {
        (void)nimble_port_deinit();
    }
}

static void set_answer(const char *name)
{
    size_t length = strlen(name);

    answer[0] = (uint8_t)(length + 1U);
    answer[1] = BLE_HS_ADV_TYPE_COMP_NAME;
    memcpy(&answer[2], name, length);
    answer_length = length + 2U;
}

static bool start(void)
{
    if (nimble_port_init() != ESP_OK)
    {
        return false;
    }
    ble_hs_cfg.sync_cb = on_sync;
    ble_hs_cfg.reset_cb = on_reset;
    ble_svc_gap_init();
    ble_svc_gatt_init();
    if ((ble_svc_gap_device_name_set(config.name) != 0) ||
        (ble_att_set_preferred_mtu(CORELY_BLE_PIECE_MAX + CORELY_BLE_MTU_OVERHEAD) != 0) ||
        (ble_gatts_count_cfg(services) != 0) || (ble_gatts_add_svcs(services) != 0))
    {
        (void)nimble_port_deinit();
        return false;
    }
    set_answer(config.name);
    nimble_port_freertos_init(run_host);
    return true;
}

corely_status_t corely_ble_init(const corely_ble_config_t *given)
{
    if ((given == NULL) || (given->name == NULL) || (given->callback == NULL) ||
        (strlen(given->name) > NAME_LETTERS))
    {
        return CORELY_E_INVALID;
    }
    if (ready)
    {
        return CORELY_E_STATE;
    }
    config = *given;
    if (mutex == NULL)
    {
        mutex = xSemaphoreCreateRecursiveMutexStatic(&mutex_storage);
    }
    ready = start();
    if (!ready)
    {
        return CORELY_E_IO;
    }
    esp_prepare_for_sleep(ESP_PREPARE_BLUETOOTH, stop_radio);
    return CORELY_OK;
}

static corely_status_t advertise(uint8_t state)
{
    if (connected())
    {
        return CORELY_E_STATE;
    }
    advert[STATE_AT] = state;
    wanted = true;
    return apply_advertising() ? CORELY_OK : CORELY_E_IO;
}

corely_status_t corely_ble_advertise(uint8_t state)
{
    if (!ready)
    {
        return CORELY_E_STATE;
    }
    lock();
    corely_status_t status = advertise(state);
    unlock();
    return status;
}

corely_status_t corely_ble_quiet(void)
{
    if (!ready)
    {
        return CORELY_E_STATE;
    }
    lock();
    wanted = false;
    (void)apply_advertising();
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
    uint16_t mtu = connected() ? ble_att_mtu(phone) : 0U;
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
    if (!subscribed)
    {
        return CORELY_E_STATE;
    }
    if (in_flight)
    {
        return CORELY_E_FULL;
    }
    struct os_mbuf *packet = ble_hs_mbuf_from_flat(data, (uint16_t)length);
    if ((packet == NULL) || (ble_gatts_indicate_custom(phone, send_handle, packet) != 0))
    {
        return CORELY_E_IO;
    }
    in_flight = true;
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
