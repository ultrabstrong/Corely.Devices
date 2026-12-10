#ifndef CORELY_DL_NETWORKS_H
#define CORELY_DL_NETWORKS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "corely/json.h"
#include "corely/status.h"

#define DL_NETWORKS_MAX 12U
#define DL_NETWORKS_SSID_MAX 32U

typedef struct
{
    char ssid[DL_NETWORKS_SSID_MAX];
    size_t length;
    int8_t rssi;
    bool open;
} dl_network_t;

typedef struct
{
    dl_network_t list[DL_NETWORKS_MAX];
    size_t count;
} dl_networks_t;

void dl_networks_clear(dl_networks_t *networks);

void dl_networks_add(dl_networks_t *networks, const dl_network_t *found);

CORELY_MUST_CHECK corely_status_t dl_networks_write(const dl_networks_t *networks,
                                                    corely_json_writer_t *writer);

#endif
