#ifndef CORELY_PORT_WIFI_H
#define CORELY_PORT_WIFI_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "corely/status.h"

#define CORELY_WIFI_SSID_MAX 32U
#define CORELY_WIFI_PASSWORD_MAX 63U
#define CORELY_WIFI_IP_MAX 15U

typedef enum
{
    CORELY_WIFI_SCANNED,
    CORELY_WIFI_JOINED,
    CORELY_WIFI_JOIN_FAILED,
    CORELY_WIFI_LOST
} corely_wifi_signal_t;

typedef struct
{
    corely_wifi_signal_t signal;
    size_t count;
} corely_wifi_event_t;

typedef void (*corely_wifi_callback_t)(void *context, const corely_wifi_event_t *event);

typedef struct
{
    corely_wifi_callback_t callback;
    void *context;
} corely_wifi_config_t;

typedef struct
{
    char ssid[CORELY_WIFI_SSID_MAX];
    size_t length;
    int8_t rssi;
    bool open;
} corely_wifi_network_t;

typedef struct
{
    const char *ssid;
    size_t ssid_length;
    const char *password;
    size_t password_length;
    uint32_t timeout_ms;
} corely_wifi_join_t;

CORELY_MUST_CHECK corely_status_t corely_wifi_init(const corely_wifi_config_t *config);

CORELY_MUST_CHECK corely_status_t corely_wifi_scan(corely_wifi_network_t *networks,
                                                   size_t capacity);

CORELY_MUST_CHECK corely_status_t corely_wifi_join(const corely_wifi_join_t *join);

CORELY_MUST_CHECK corely_status_t corely_wifi_leave(void);

CORELY_MUST_CHECK corely_status_t corely_wifi_ip(char out[CORELY_WIFI_IP_MAX + 1U]);

CORELY_MUST_CHECK corely_status_t corely_wifi_rssi(int8_t *rssi);

#endif
