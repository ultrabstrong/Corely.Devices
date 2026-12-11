#include "corely/port/wifi.h"

#include <stdatomic.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "corely/emulator.h"
#include "corely/status.h"
#include "esp_err.h"
#include "esp_eth.h"
#include "esp_eth_mac_openeth.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_timer.h"

#define US_PER_MS 1000ULL
#define NEGOTIATE_MS 100U
#define SCAN_US 100000ULL
#define RSSI (-50)

typedef enum
{
    WIFI_OFF,
    WIFI_READY,
    WIFI_JOINING,
    WIFI_ON
} wifi_state_t;

static corely_wifi_config_t config;
static _Atomic wifi_state_t state;
static esp_eth_handle_t ethernet;
static esp_netif_t *station;
static esp_timer_handle_t join_timer;
static esp_timer_handle_t scan_timer;

static void tell(corely_wifi_signal_t signal, size_t count)
{
    const corely_wifi_event_t event = {signal, count};

    config.callback(config.context, &event);
}

static void on_address(void *context, esp_event_base_t base, int32_t id, void *data)
{
    (void)context;
    (void)base;
    (void)id;
    (void)data;
    wifi_state_t joining = WIFI_JOINING;

    if (atomic_compare_exchange_strong(&state, &joining, WIFI_ON))
    {
        (void)esp_timer_stop(join_timer);
        tell(CORELY_WIFI_JOINED, 0U);
    }
}

static void on_late(void *context)
{
    (void)context;
    wifi_state_t joining = WIFI_JOINING;

    if (atomic_compare_exchange_strong(&state, &joining, WIFI_READY))
    {
        (void)esp_eth_stop(ethernet);
        tell(CORELY_WIFI_JOIN_FAILED, 0U);
    }
}

static void on_scanned(void *context)
{
    (void)context;
    tell(CORELY_WIFI_SCANNED, 1U);
}

static bool start_ethernet(void)
{
    const eth_mac_config_t mac = ETH_MAC_DEFAULT_CONFIG();
    eth_phy_config_t phy = ETH_PHY_DEFAULT_CONFIG();
    const esp_netif_config_t interface = ESP_NETIF_DEFAULT_ETH();

    phy.autonego_timeout_ms = NEGOTIATE_MS;
    const esp_eth_config_t driver =
        ETH_DEFAULT_CONFIG(esp_eth_mac_new_openeth(&mac), esp_eth_phy_new_generic(&phy));
    station = esp_netif_new(&interface);
    return (station != NULL) && (esp_eth_driver_install(&driver, &ethernet) == ESP_OK) &&
           (esp_netif_attach(station, esp_eth_new_netif_glue(ethernet)) == ESP_OK) &&
           (esp_event_handler_register(IP_EVENT, IP_EVENT_ETH_GOT_IP, on_address, NULL) == ESP_OK);
}

static bool start_timers(void)
{
    const esp_timer_create_args_t late = {.callback = on_late, .name = "join"};
    const esp_timer_create_args_t scanned = {.callback = on_scanned, .name = "scan"};

    return (esp_timer_create(&late, &join_timer) == ESP_OK) &&
           (esp_timer_create(&scanned, &scan_timer) == ESP_OK);
}

corely_status_t corely_wifi_init(const corely_wifi_config_t *given)
{
    if ((given == NULL) || (given->callback == NULL))
    {
        return CORELY_E_INVALID;
    }
    if (state != WIFI_OFF)
    {
        return CORELY_E_STATE;
    }
    config = *given;
    if ((esp_netif_init() != ESP_OK) || (esp_event_loop_create_default() != ESP_OK) ||
        !start_ethernet() || !start_timers())
    {
        return CORELY_E_IO;
    }
    state = WIFI_READY;
    return CORELY_OK;
}

corely_status_t corely_wifi_scan(corely_wifi_network_t *networks, size_t capacity)
{
    if ((networks == NULL) || (capacity == 0U))
    {
        return CORELY_E_INVALID;
    }
    if ((state == WIFI_OFF) || (state == WIFI_JOINING))
    {
        return CORELY_E_STATE;
    }
    memset(&networks[0], 0, sizeof(networks[0]));
    networks[0].length = sizeof(CORELY_EMULATOR_SSID) - 1U;
    memcpy(networks[0].ssid, CORELY_EMULATOR_SSID, networks[0].length);
    networks[0].rssi = RSSI;
    return (esp_timer_start_once(scan_timer, SCAN_US) == ESP_OK) ? CORELY_OK : CORELY_E_STATE;
}

static bool is_emulated(const corely_wifi_join_t *join)
{
    return (join->ssid_length == (sizeof(CORELY_EMULATOR_SSID) - 1U)) &&
           (memcmp(join->ssid, CORELY_EMULATOR_SSID, join->ssid_length) == 0);
}

corely_status_t corely_wifi_join(const corely_wifi_join_t *join)
{
    if ((join == NULL) || (join->ssid == NULL) || (join->ssid_length == 0U) ||
        (join->ssid_length > CORELY_WIFI_SSID_MAX))
    {
        return CORELY_E_INVALID;
    }
    if ((state == WIFI_OFF) || (state == WIFI_JOINING))
    {
        return CORELY_E_STATE;
    }
    if (state == WIFI_ON)
    {
        (void)esp_eth_stop(ethernet);
    }
    state = WIFI_JOINING;
    if ((esp_timer_start_once(join_timer, (uint64_t)join->timeout_ms * US_PER_MS) != ESP_OK) ||
        (is_emulated(join) && (esp_eth_start(ethernet) != ESP_OK)))
    {
        state = WIFI_READY;
        return CORELY_E_IO;
    }
    return CORELY_OK;
}

corely_status_t corely_wifi_leave(void)
{
    if (state == WIFI_OFF)
    {
        return CORELY_E_STATE;
    }
    (void)esp_timer_stop(join_timer);
    state = WIFI_READY;
    (void)esp_eth_stop(ethernet);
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
    if (rssi == NULL)
    {
        return CORELY_E_INVALID;
    }
    if (state != WIFI_ON)
    {
        return CORELY_E_NO_LINK;
    }
    *rssi = RSSI;
    return CORELY_OK;
}
