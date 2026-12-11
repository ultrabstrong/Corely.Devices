#include "corely/port/wifi.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "corely/crc.h"
#include "corely/status.h"
#include "esp_attr.h"
#include "esp_err.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "sleep.h"

#define US_PER_MS 1000ULL
#define JOIN_TRIES 3U
#define BSSID_BYTES 6U
#define FIRST_CHANNEL 1U
#define CHANNELS 11U

typedef enum
{
    WIFI_OFF,
    WIFI_READY,
    WIFI_JOINING,
    WIFI_ON
} wifi_state_t;

typedef struct
{
    char ssid[CORELY_WIFI_SSID_MAX];
    uint32_t ssid_length;
    uint8_t bssid[BSSID_BYTES];
    uint8_t channel;
    uint32_t crc;
} place_t;

static RTC_NOINIT_ATTR place_t last;
static StaticSemaphore_t mutex_storage;
static SemaphoreHandle_t mutex;
static corely_wifi_config_t config;
static wifi_state_t state;
static wifi_config_t wanted;
static size_t ssid_length;
static esp_netif_t *station;
static esp_timer_handle_t join_timer;
static bool radio;
static bool at_last_place;
static uint32_t tries_left;
static corely_wifi_network_t *scan_out;
static size_t scan_capacity;
static size_t scan_count;

static void lock(void)
{
    (void)xSemaphoreTake(mutex, portMAX_DELAY);
}

static void unlock(void)
{
    (void)xSemaphoreGive(mutex);
}

static void tell(corely_wifi_signal_t signal, size_t count)
{
    const corely_wifi_event_t event = {signal, count};

    config.callback(config.context, &event);
}

static uint32_t place_crc(void)
{
    return corely_crc32((const uint8_t *)&last, offsetof(place_t, crc));
}

static void forget_place(void)
{
    memset(&last, 0, sizeof(last));
    last.crc = ~place_crc();
}

static bool knows_place(void)
{
    return (last.crc == place_crc()) && (last.ssid_length == ssid_length) &&
           (memcmp(last.ssid, wanted.sta.ssid, ssid_length) == 0);
}

static void remember_place(void)
{
    wifi_ap_record_t found;

    if (esp_wifi_sta_get_ap_info(&found) != ESP_OK)
    {
        return;
    }
    memset(&last, 0, sizeof(last));
    memcpy(last.ssid, wanted.sta.ssid, ssid_length);
    last.ssid_length = (uint32_t)ssid_length;
    memcpy(last.bssid, found.bssid, sizeof(last.bssid));
    last.channel = found.primary;
    last.crc = place_crc();
}

static void look_everywhere(void)
{
    at_last_place = false;
    wanted.sta.bssid_set = false;
    wanted.sta.channel = 0U;
    wanted.sta.scan_method = WIFI_ALL_CHANNEL_SCAN;
    tries_left = JOIN_TRIES;
}

static void look_at_last_place(void)
{
    at_last_place = true;
    wanted.sta.bssid_set = true;
    memcpy(wanted.sta.bssid, last.bssid, sizeof(last.bssid));
    wanted.sta.channel = last.channel;
    wanted.sta.scan_method = WIFI_FAST_SCAN;
    tries_left = 1U;
}

static bool try_join(void)
{
    tries_left--;
    return (esp_wifi_set_config(WIFI_IF_STA, &wanted) == ESP_OK) && (esp_wifi_connect() == ESP_OK);
}

static void go_off(void)
{
    (void)esp_timer_stop(join_timer);
    state = WIFI_READY;
    (void)esp_wifi_disconnect();
}

static bool is_refused(uint8_t reason)
{
    switch (reason)
    {
        case WIFI_REASON_MIC_FAILURE:
        case WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT:
        case WIFI_REASON_AUTH_FAIL:
        case WIFI_REASON_HANDSHAKE_TIMEOUT:
        case WIFI_REASON_NO_AP_FOUND_W_COMPATIBLE_SECURITY:
        case WIFI_REASON_NO_AP_FOUND_IN_AUTHMODE_THRESHOLD:
            return true;
        default:
            return false;
    }
}

static void fail_join(void)
{
    go_off();
    tell(CORELY_WIFI_JOIN_FAILED, 0U);
}

static void missed(uint8_t reason)
{
    bool refused = is_refused(reason) && !at_last_place;

    if (at_last_place)
    {
        forget_place();
        look_everywhere();
    }
    if (refused || (tries_left == 0U) || !try_join())
    {
        fail_join();
    }
}

static void on_disconnected(const wifi_event_sta_disconnected_t *event)
{
    if ((state == WIFI_JOINING) && (event->reason != (uint8_t)WIFI_REASON_ASSOC_LEAVE))
    {
        missed(event->reason);
    }
    else if (state == WIFI_ON)
    {
        go_off();
        tell(CORELY_WIFI_LOST, 0U);
    }
    else
    {
        return;
    }
}

static void on_address(void)
{
    if (state == WIFI_JOINING)
    {
        (void)esp_timer_stop(join_timer);
        state = WIFI_ON;
        remember_place();
        tell(CORELY_WIFI_JOINED, 0U);
    }
}

static void on_address_lost(void)
{
    if (state == WIFI_ON)
    {
        go_off();
        tell(CORELY_WIFI_LOST, 0U);
    }
}

static bool is_same(const corely_wifi_network_t *network, const char *ssid, size_t length)
{
    return (network->length == length) && (memcmp(network->ssid, ssid, length) == 0);
}

static corely_wifi_network_t *place_for(const char *ssid, size_t length)
{
    corely_wifi_network_t *weakest = &scan_out[0];

    for (size_t i = 0U; i < scan_count; i++)
    {
        if (is_same(&scan_out[i], ssid, length))
        {
            return &scan_out[i];
        }
        if (scan_out[i].rssi < weakest->rssi)
        {
            weakest = &scan_out[i];
        }
    }
    if (scan_count < scan_capacity)
    {
        corely_wifi_network_t *added = &scan_out[scan_count];
        added->rssi = INT8_MIN;
        scan_count++;
        return added;
    }
    return weakest;
}

static void hear(const wifi_ap_record_t *found)
{
    const char *ssid = (const char *)found->ssid;
    size_t length = strnlen(ssid, CORELY_WIFI_SSID_MAX);

    if (length == 0U)
    {
        return;
    }
    corely_wifi_network_t *place = place_for(ssid, length);
    if (found->rssi > place->rssi)
    {
        memcpy(place->ssid, ssid, length);
        place->length = length;
        place->rssi = found->rssi;
        place->open = found->authmode == WIFI_AUTH_OPEN;
    }
}

static void on_scanned(void)
{
    wifi_ap_record_t found;

    while ((scan_out != NULL) && (esp_wifi_scan_get_ap_record(&found) == ESP_OK))
    {
        hear(&found);
    }
    (void)esp_wifi_clear_ap_list();
    if (scan_out != NULL)
    {
        scan_out = NULL;
        tell(CORELY_WIFI_SCANNED, scan_count);
    }
}

static void on_wifi(void *context, esp_event_base_t base, int32_t id, void *data)
{
    (void)context;
    (void)base;
    lock();
    if (id == (int32_t)WIFI_EVENT_STA_DISCONNECTED)
    {
        on_disconnected(data);
    }
    else if (id == (int32_t)WIFI_EVENT_SCAN_DONE)
    {
        on_scanned();
    }
    unlock();
}

static void on_ip(void *context, esp_event_base_t base, int32_t id, void *data)
{
    (void)context;
    (void)base;
    (void)data;
    lock();
    if (id == (int32_t)IP_EVENT_STA_GOT_IP)
    {
        on_address();
    }
    else if (id == (int32_t)IP_EVENT_STA_LOST_IP)
    {
        on_address_lost();
    }
    unlock();
}

static void on_late(void *context)
{
    (void)context;
    lock();
    if (state == WIFI_JOINING)
    {
        fail_join();
    }
    unlock();
}

static bool start_network(void)
{
    const esp_timer_create_args_t late = {.callback = on_late, .name = "join"};

    if ((esp_netif_init() != ESP_OK) || (esp_event_loop_create_default() != ESP_OK))
    {
        return false;
    }
    station = esp_netif_create_default_wifi_sta();
    return (station != NULL) && (esp_timer_create(&late, &join_timer) == ESP_OK) &&
           (esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, on_wifi, NULL) == ESP_OK) &&
           (esp_event_handler_register(IP_EVENT, ESP_EVENT_ANY_ID, on_ip, NULL) == ESP_OK);
}

static void stop_radio(void)
{
    (void)esp_wifi_stop();
}

static bool start_radio(void)
{
    wifi_init_config_t driver = WIFI_INIT_CONFIG_DEFAULT();
    const wifi_country_t country = {
        .cc = "US",
        .schan = FIRST_CHANNEL,
        .nchan = CHANNELS,
        .policy = WIFI_COUNTRY_POLICY_MANUAL,
    };

    if (radio)
    {
        return true;
    }
    driver.nvs_enable = 0;
    if ((esp_wifi_init(&driver) != ESP_OK) || (esp_wifi_set_storage(WIFI_STORAGE_RAM) != ESP_OK) ||
        (esp_wifi_set_mode(WIFI_MODE_STA) != ESP_OK) ||
        (esp_wifi_set_country(&country) != ESP_OK) || (esp_wifi_start() != ESP_OK))
    {
        (void)esp_wifi_stop();
        (void)esp_wifi_deinit();
        return false;
    }
    radio = true;
    esp_prepare_for_sleep(ESP_PREPARE_WIFI, stop_radio);
    return true;
}

corely_status_t corely_wifi_init(const corely_wifi_config_t *given)
{
    if ((given == NULL) || (given->callback == NULL))
    {
        return CORELY_E_INVALID;
    }
    if (mutex != NULL)
    {
        return CORELY_E_STATE;
    }
    config = *given;
    mutex = xSemaphoreCreateMutexStatic(&mutex_storage);
    if (!start_network())
    {
        return CORELY_E_IO;
    }
    state = WIFI_READY;
    return CORELY_OK;
}

static corely_status_t scan(corely_wifi_network_t *networks, size_t capacity)
{
    const wifi_scan_config_t everything = {0};

    if ((state == WIFI_JOINING) || (scan_out != NULL))
    {
        return CORELY_E_STATE;
    }
    if (!start_radio())
    {
        return CORELY_E_IO;
    }
    scan_out = networks;
    scan_capacity = capacity;
    scan_count = 0U;
    if (esp_wifi_scan_start(&everything, false) != ESP_OK)
    {
        scan_out = NULL;
        return CORELY_E_IO;
    }
    return CORELY_OK;
}

corely_status_t corely_wifi_scan(corely_wifi_network_t *networks, size_t capacity)
{
    if ((networks == NULL) || (capacity == 0U))
    {
        return CORELY_E_INVALID;
    }
    if (state == WIFI_OFF)
    {
        return CORELY_E_STATE;
    }
    lock();
    corely_status_t status = scan(networks, capacity);
    unlock();
    return status;
}

static void choose(const corely_wifi_join_t *join)
{
    memset(&wanted, 0, sizeof(wanted));
    memcpy(wanted.sta.ssid, join->ssid, join->ssid_length);
    ssid_length = join->ssid_length;
    if (join->password_length > 0U)
    {
        memcpy(wanted.sta.password, join->password, join->password_length);
    }
    wanted.sta.threshold.authmode =
        (join->password_length > 0U) ? WIFI_AUTH_WPA2_PSK : WIFI_AUTH_OPEN;
    wanted.sta.sort_method = WIFI_CONNECT_AP_BY_SIGNAL;
    wanted.sta.sae_pwe_h2e = WPA3_SAE_PWE_BOTH;
    wanted.sta.pmf_cfg.capable = true;
    if (knows_place())
    {
        look_at_last_place();
    }
    else
    {
        look_everywhere();
    }
}

static corely_status_t start_join(const corely_wifi_join_t *join)
{
    if (state == WIFI_JOINING)
    {
        return CORELY_E_STATE;
    }
    if (!start_radio())
    {
        return CORELY_E_IO;
    }
    if (scan_out != NULL)
    {
        (void)esp_wifi_scan_stop();
    }
    go_off();
    choose(join);
    if (!try_join() ||
        (esp_timer_start_once(join_timer, (uint64_t)join->timeout_ms * US_PER_MS) != ESP_OK))
    {
        go_off();
        return CORELY_E_IO;
    }
    state = WIFI_JOINING;
    return CORELY_OK;
}

corely_status_t corely_wifi_join(const corely_wifi_join_t *join)
{
    if ((join == NULL) || (join->ssid == NULL) || (join->ssid_length == 0U) ||
        (join->ssid_length > CORELY_WIFI_SSID_MAX) ||
        (join->password_length > CORELY_WIFI_PASSWORD_MAX) ||
        ((join->password == NULL) && (join->password_length > 0U)))
    {
        return CORELY_E_INVALID;
    }
    if (state == WIFI_OFF)
    {
        return CORELY_E_STATE;
    }
    lock();
    corely_status_t status = start_join(join);
    unlock();
    return status;
}

corely_status_t corely_wifi_leave(void)
{
    if (state == WIFI_OFF)
    {
        return CORELY_E_STATE;
    }
    lock();
    go_off();
    unlock();
    return CORELY_OK;
}

corely_status_t corely_wifi_ip(char out[CORELY_WIFI_IP_MAX + 1U])
{
    esp_netif_ip_info_t info;

    if ((state != WIFI_ON) || (esp_netif_get_ip_info(station, &info) != ESP_OK))
    {
        return CORELY_E_NO_LINK;
    }
    return (esp_ip4addr_ntoa(&info.ip, out, (int)(CORELY_WIFI_IP_MAX + 1U)) != NULL)
               ? CORELY_OK
               : CORELY_E_TOO_LARGE;
}

corely_status_t corely_wifi_rssi(int8_t *rssi)
{
    wifi_ap_record_t found;

    if (rssi == NULL)
    {
        return CORELY_E_INVALID;
    }
    if (state != WIFI_ON)
    {
        return CORELY_E_NO_LINK;
    }
    if (esp_wifi_sta_get_ap_info(&found) != ESP_OK)
    {
        return CORELY_E_IO;
    }
    *rssi = found.rssi;
    return CORELY_OK;
}
