#include "corely/port/wifi.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "corely/pico/radio.h"
#include "corely/status.h"
#include "lwip/dhcp.h"
#include "lwip/ip4_addr.h"
#include "lwip/netif.h"
#include "pico/async_context.h"
#include "pico/cyw43_arch.h"
#include "pico/time.h"

#define BUSY_POLL_MS 20U
#define IDLE_POLL_MS 250U
#define JOIN_TRIES 3U

typedef enum
{
    WIFI_OFF,
    WIFI_READY,
    WIFI_JOINING,
    WIFI_ON
} wifi_state_t;

static corely_wifi_config_t config;
static wifi_state_t state;
static char ssid[CORELY_WIFI_SSID_MAX];
static char password[CORELY_WIFI_PASSWORD_MAX];
static size_t ssid_length;
static size_t password_length;
static uint32_t tries_left;
static absolute_time_t join_until;
static corely_wifi_network_t *scan_out;
static size_t scan_capacity;
static size_t scan_count;

static void tell(corely_wifi_signal_t signal, size_t count)
{
    const corely_wifi_event_t event = {signal, count};

    config.callback(config.context, &event);
}

static struct netif *station(void)
{
    return &cyw43_state.netif[CYW43_ITF_STA];
}

static int link_status(void)
{
    return cyw43_tcpip_link_status(&cyw43_state, CYW43_ITF_STA);
}

static void forget_address(void)
{
    dhcp_stop(station());
    netif_set_addr(station(), IP4_ADDR_ANY4, IP4_ADDR_ANY4, IP4_ADDR_ANY4);
    (void)dhcp_start(station());
}

static void go_off(void)
{
    state = WIFI_READY;
    (void)cyw43_wifi_leave(&cyw43_state, CYW43_ITF_STA);
    forget_address();
}

static bool try_join(void)
{
    uint32_t auth = (password_length == 0U) ? CYW43_AUTH_OPEN : CYW43_AUTH_WPA3_WPA2_AES_PSK;

    tries_left--;
    return cyw43_wifi_join(&cyw43_state, ssid_length, (const uint8_t *)ssid, password_length,
                           (const uint8_t *)password, auth, NULL, CYW43_CHANNEL_NONE) == 0;
}

static bool missed_network(int link)
{
    return ((link == CYW43_LINK_NONET) || (link == CYW43_LINK_FAIL)) && (tries_left > 0U) &&
           !time_reached(join_until);
}

static void check_scan(void)
{
    if ((scan_out != NULL) && !cyw43_wifi_scan_active(&cyw43_state))
    {
        scan_out = NULL;
        tell(CORELY_WIFI_SCANNED, scan_count);
    }
}

static void check_link(void)
{
    int link = link_status();

    if ((state == WIFI_JOINING) && (link == CYW43_LINK_UP))
    {
        state = WIFI_ON;
        tell(CORELY_WIFI_JOINED, 0U);
    }
    else if ((state == WIFI_JOINING) && missed_network(link) && try_join())
    {
        return;
    }
    else if ((state == WIFI_JOINING) && ((link < 0) || time_reached(join_until)))
    {
        go_off();
        tell(CORELY_WIFI_JOIN_FAILED, 0U);
    }
    else if ((state == WIFI_ON) && (link != CYW43_LINK_UP))
    {
        go_off();
        tell(CORELY_WIFI_LOST, 0U);
    }
    else
    {
        return;
    }
}

static void poll(async_context_t *context, async_at_time_worker_t *worker)
{
    check_scan();
    check_link();
    bool busy = (state == WIFI_JOINING) || (scan_out != NULL);
    (void)async_context_add_at_time_worker_in_ms(context, worker,
                                                 busy ? BUSY_POLL_MS : IDLE_POLL_MS);
}

static async_at_time_worker_t poller = {.do_work = poll};

static void poll_soon(void)
{
    async_context_t *context = cyw43_arch_async_context();

    (void)async_context_remove_at_time_worker(context, &poller);
    (void)async_context_add_at_time_worker_in_ms(context, &poller, BUSY_POLL_MS);
}

static bool is_same(const corely_wifi_network_t *network, const cyw43_ev_scan_result_t *result)
{
    return (network->length == result->ssid_len) &&
           (memcmp(network->ssid, result->ssid, network->length) == 0);
}

static corely_wifi_network_t *place_for(const cyw43_ev_scan_result_t *result)
{
    corely_wifi_network_t *weakest = &scan_out[0];

    for (size_t i = 0U; i < scan_count; i++)
    {
        if (is_same(&scan_out[i], result))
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

static int heard(void *context, const cyw43_ev_scan_result_t *result)
{
    (void)context;
    if ((result == NULL) || (scan_out == NULL) || (result->ssid_len == 0U) ||
        (result->ssid_len > CORELY_WIFI_SSID_MAX))
    {
        return 0;
    }
    corely_wifi_network_t *place = place_for(result);
    if (result->rssi > place->rssi)
    {
        memcpy(place->ssid, result->ssid, result->ssid_len);
        place->length = result->ssid_len;
        place->rssi = (result->rssi < INT8_MAX) ? (int8_t)result->rssi : INT8_MAX;
        place->open = result->auth_mode == 0U;
    }
    return 0;
}

corely_status_t corely_wifi_init(const corely_wifi_config_t *given)
{
    if ((given == NULL) || (given->callback == NULL))
    {
        return CORELY_E_INVALID;
    }
    if (!corely_pico_radio_ready() || (state != WIFI_OFF))
    {
        return CORELY_E_STATE;
    }
    config = *given;
    state = WIFI_READY;
    cyw43_arch_enable_sta_mode();
    cyw43_arch_lwip_begin();
    poll_soon();
    cyw43_arch_lwip_end();
    return CORELY_OK;
}

static corely_status_t scan(corely_wifi_network_t *networks, size_t capacity)
{
    cyw43_wifi_scan_options_t options;

    if ((state == WIFI_OFF) || (state == WIFI_JOINING) || (scan_out != NULL))
    {
        return CORELY_E_STATE;
    }
    memset(&options, 0, sizeof(options));
    scan_out = networks;
    scan_capacity = capacity;
    scan_count = 0U;
    if (cyw43_wifi_scan(&cyw43_state, &options, NULL, heard) != 0)
    {
        scan_out = NULL;
        return CORELY_E_IO;
    }
    poll_soon();
    return CORELY_OK;
}

corely_status_t corely_wifi_scan(corely_wifi_network_t *networks, size_t capacity)
{
    if ((networks == NULL) || (capacity == 0U))
    {
        return CORELY_E_INVALID;
    }
    if (!corely_pico_radio_ready())
    {
        return CORELY_E_STATE;
    }
    cyw43_arch_lwip_begin();
    corely_status_t status = scan(networks, capacity);
    cyw43_arch_lwip_end();
    return status;
}

static corely_status_t start_join(const corely_wifi_join_t *join)
{
    if ((state == WIFI_OFF) || (state == WIFI_JOINING))
    {
        return CORELY_E_STATE;
    }
    go_off();
    memcpy(ssid, join->ssid, join->ssid_length);
    ssid_length = join->ssid_length;
    if (join->password_length > 0U)
    {
        memcpy(password, join->password, join->password_length);
    }
    password_length = join->password_length;
    tries_left = JOIN_TRIES;
    if (!try_join())
    {
        return CORELY_E_IO;
    }
    state = WIFI_JOINING;
    join_until = make_timeout_time_ms(join->timeout_ms);
    poll_soon();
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
    if (!corely_pico_radio_ready())
    {
        return CORELY_E_STATE;
    }
    cyw43_arch_lwip_begin();
    corely_status_t status = start_join(join);
    cyw43_arch_lwip_end();
    return status;
}

corely_status_t corely_wifi_leave(void)
{
    if (!corely_pico_radio_ready() || (state == WIFI_OFF))
    {
        return CORELY_E_STATE;
    }
    cyw43_arch_lwip_begin();
    go_off();
    cyw43_arch_lwip_end();
    return CORELY_OK;
}

corely_status_t corely_wifi_ip(char out[CORELY_WIFI_IP_MAX + 1U])
{
    if (state != WIFI_ON)
    {
        return CORELY_E_NO_LINK;
    }
    cyw43_arch_lwip_begin();
    const char *text =
        ip4addr_ntoa_r(netif_ip4_addr(station()), out, (int)(CORELY_WIFI_IP_MAX + 1U));
    cyw43_arch_lwip_end();
    return (text != NULL) ? CORELY_OK : CORELY_E_TOO_LARGE;
}

corely_status_t corely_wifi_rssi(int8_t *rssi)
{
    int32_t value = 0;

    if (rssi == NULL)
    {
        return CORELY_E_INVALID;
    }
    if (state != WIFI_ON)
    {
        return CORELY_E_NO_LINK;
    }
    if (cyw43_wifi_get_rssi(&cyw43_state, &value) != 0)
    {
        return CORELY_E_IO;
    }
    *rssi = ((value >= INT8_MIN) && (value <= 0)) ? (int8_t)value : INT8_MIN;
    return CORELY_OK;
}
