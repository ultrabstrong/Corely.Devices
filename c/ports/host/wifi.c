#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "corely/host/wifi.h"
#include "corely/port/wifi.h"
#include "corely/status.h"

typedef enum
{
    WIFI_OFF,
    WIFI_READY,
    WIFI_JOINING,
    WIFI_ON
} wifi_state_t;

static corely_wifi_config_t config;
static wifi_state_t state;
static corely_wifi_network_t *scan_out;
static size_t scan_capacity;
static char own_ssid[CORELY_WIFI_SSID_MAX + 1U];
static char own_password[CORELY_WIFI_PASSWORD_MAX + 1U];
static int8_t strength;

static void tell(corely_wifi_signal_t signal, size_t count)
{
    const corely_wifi_event_t event = {signal, count};

    config.callback(config.context, &event);
}

void corely_host_wifi_reset(void)
{
    memset(&config, 0, sizeof(config));
    state = WIFI_OFF;
    scan_out = NULL;
    own_ssid[0] = '\0';
    own_password[0] = '\0';
}

corely_status_t corely_host_wifi_scanned(const corely_wifi_network_t *networks, size_t count)
{
    if (scan_out == NULL)
    {
        return CORELY_E_STATE;
    }
    size_t kept = (count < scan_capacity) ? count : scan_capacity;
    if (kept > 0U)
    {
        memcpy(scan_out, networks, kept * sizeof(*networks));
    }
    scan_out = NULL;
    tell(CORELY_WIFI_SCANNED, kept);
    return CORELY_OK;
}

corely_status_t corely_host_wifi_joined(bool joined, int8_t rssi)
{
    if (state != WIFI_JOINING)
    {
        return CORELY_E_STATE;
    }
    state = joined ? WIFI_ON : WIFI_READY;
    strength = rssi;
    tell(joined ? CORELY_WIFI_JOINED : CORELY_WIFI_JOIN_FAILED, 0U);
    return CORELY_OK;
}

void corely_host_wifi_lose(void)
{
    if (state == WIFI_ON)
    {
        state = WIFI_READY;
        tell(CORELY_WIFI_LOST, 0U);
    }
}

bool corely_host_wifi_joining(char ssid[CORELY_WIFI_SSID_MAX + 1U],
                              char password[CORELY_WIFI_PASSWORD_MAX + 1U])
{
    memcpy(ssid, own_ssid, sizeof(own_ssid));
    memcpy(password, own_password, sizeof(own_password));
    return state == WIFI_JOINING;
}

corely_status_t corely_wifi_init(const corely_wifi_config_t *given)
{
    if ((given == NULL) || (given->callback == NULL))
    {
        return CORELY_E_INVALID;
    }
    config = *given;
    state = WIFI_READY;
    return CORELY_OK;
}

corely_status_t corely_wifi_scan(corely_wifi_network_t *networks, size_t capacity)
{
    if ((networks == NULL) || (capacity == 0U))
    {
        return CORELY_E_INVALID;
    }
    if ((state == WIFI_OFF) || (state == WIFI_JOINING) || (scan_out != NULL))
    {
        return CORELY_E_STATE;
    }
    scan_out = networks;
    scan_capacity = capacity;
    return CORELY_OK;
}

corely_status_t corely_wifi_join(const corely_wifi_join_t *join)
{
    if ((join == NULL) || (join->ssid_length == 0U) || (join->ssid_length > CORELY_WIFI_SSID_MAX) ||
        (join->password_length > CORELY_WIFI_PASSWORD_MAX))
    {
        return CORELY_E_INVALID;
    }
    if ((state == WIFI_OFF) || (state == WIFI_JOINING))
    {
        return CORELY_E_STATE;
    }
    memcpy(own_ssid, join->ssid, join->ssid_length);
    own_ssid[join->ssid_length] = '\0';
    if (join->password_length > 0U)
    {
        memcpy(own_password, join->password, join->password_length);
    }
    own_password[join->password_length] = '\0';
    state = WIFI_JOINING;
    return CORELY_OK;
}

corely_status_t corely_wifi_leave(void)
{
    if (state == WIFI_OFF)
    {
        return CORELY_E_STATE;
    }
    state = WIFI_READY;
    return CORELY_OK;
}

corely_status_t corely_wifi_ip(char out[CORELY_WIFI_IP_MAX + 1U])
{
    static const char address[] = "10.0.0.5";

    if (state != WIFI_ON)
    {
        return CORELY_E_NO_LINK;
    }
    memcpy(out, address, sizeof(address));
    return CORELY_OK;
}

corely_status_t corely_wifi_rssi(int8_t *rssi)
{
    if (state != WIFI_ON)
    {
        return CORELY_E_NO_LINK;
    }
    *rssi = strength;
    return CORELY_OK;
}
