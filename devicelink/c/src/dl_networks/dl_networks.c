#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "corely/dl_networks.h"
#include "corely/json.h"
#include "corely/status.h"

#define NAME(text) (text), (sizeof(text) - 1U)
#define QUOTED_MAX ((2U * DL_NETWORKS_SSID_MAX) + 2U)

static bool starts_with(const dl_network_t *network, const char *prefix, size_t length)
{
    return (network->length >= length) && (memcmp(network->ssid, prefix, length) == 0);
}

static bool is_readable(const dl_network_t *network)
{
    char quoted[QUOTED_MAX];
    corely_json_writer_t writer;

    for (size_t i = 0U; i < network->length; i++)
    {
        if ((uint8_t)network->ssid[i] < 0x20U)
        {
            return false;
        }
    }
    corely_json_writer_init(&writer, quoted, sizeof(quoted));
    return corely_json_string(&writer, network->ssid, network->length) == CORELY_OK;
}

static bool is_shown(const dl_network_t *network)
{
    return (network->length > 0U) && (network->length <= sizeof(network->ssid)) &&
           (!starts_with(network, NAME("DIRECT-"))) && (!starts_with(network, NAME("["))) &&
           is_readable(network);
}

static size_t find(const dl_networks_t *networks, const dl_network_t *found)
{
    size_t at = 0U;

    while ((at < networks->count) &&
           ((networks->list[at].length != found->length) ||
            (memcmp(networks->list[at].ssid, found->ssid, found->length) != 0)))
    {
        at++;
    }
    return at;
}

static size_t place(const dl_networks_t *networks, int8_t rssi)
{
    size_t at = 0U;

    while ((at < networks->count) && (networks->list[at].rssi >= rssi))
    {
        at++;
    }
    return at;
}

void dl_networks_clear(dl_networks_t *networks)
{
    memset(networks, 0, sizeof(*networks));
}

void dl_networks_add(dl_networks_t *networks, const dl_network_t *found)
{
    if (!is_shown(found))
    {
        return;
    }
    size_t last = find(networks, found);
    size_t at = place(networks, found->rssi);
    if (at > last)
    {
        return;
    }
    if (last == networks->count)
    {
        if (networks->count < DL_NETWORKS_MAX)
        {
            networks->count++;
        }
        else
        {
            last--;
        }
    }
    if (at > last)
    {
        return;
    }
    memmove(&networks->list[at + 1U], &networks->list[at], (last - at) * sizeof(networks->list[0]));
    networks->list[at] = *found;
}

static size_t room_for(const dl_network_t *network)
{
    static const char most[] = ",{\"ssid\":\"\",\"rssi\":-128,\"open\":false}]}";
    size_t room = (sizeof(most) - 1U) + network->length;

    for (size_t i = 0U; i < network->length; i++)
    {
        if ((network->ssid[i] == '"') || (network->ssid[i] == '\\'))
        {
            room++;
        }
    }
    return room;
}

static corely_status_t first_failure(corely_status_t status, corely_status_t next)
{
    return (status != CORELY_OK) ? status : next;
}

static corely_status_t write_one(const dl_network_t *network, corely_json_writer_t *writer)
{
    corely_status_t status = corely_json_begin_object(writer);

    status = first_failure(status, corely_json_key(writer, NAME("ssid")));
    status = first_failure(status, corely_json_string(writer, network->ssid, network->length));
    status = first_failure(status, corely_json_key(writer, NAME("rssi")));
    status = first_failure(status, corely_json_int(writer, (int64_t)network->rssi));
    status = first_failure(status, corely_json_key(writer, NAME("open")));
    status = first_failure(status, corely_json_bool(writer, network->open));
    return first_failure(status, corely_json_end_object(writer));
}

corely_status_t dl_networks_write(const dl_networks_t *networks, corely_json_writer_t *writer)
{
    corely_status_t status = corely_json_key(writer, NAME("networks"));

    status = first_failure(status, corely_json_begin_array(writer));
    for (size_t i = 0U; (i < networks->count) && (status == CORELY_OK); i++)
    {
        if (room_for(&networks->list[i]) > (writer->capacity - writer->length))
        {
            break;
        }
        status = write_one(&networks->list[i], writer);
    }
    return first_failure(status, corely_json_end_array(writer));
}
