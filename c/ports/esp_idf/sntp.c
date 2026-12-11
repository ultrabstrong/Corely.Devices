#include "corely/port/sntp.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "corely/port/rand.h"
#include "corely/status.h"
#include "esp_err.h"
#include "esp_netif.h"
#include "lwip/dns.h"
#include "lwip/ip_addr.h"
#include "lwip/pbuf.h"
#include "lwip/tcpip.h"
#include "lwip/timeouts.h"
#include "lwip/udp.h"

#define SERVER "pool.ntp.org"
#define PORT 123U
#define PACKET_BYTES 48U
#define CLIENT_V4 0x23U
#define MODE_MASK 0x07U
#define MODE_SERVER 4U
#define LEAP_SHIFT 6U
#define LEAP_UNSET 3U
#define STRATUM_AT 1U
#define STRATUM_MAX 15U
#define ECHO_AT 24U
#define SENT_AT 40U
#define COOKIE_BYTES 8U
#define TRIES 3U
#define RETRY_MS 2000U
#define SECONDS_1900_TO_1970 2208988800LL
#define ERA_SECONDS 4294967296LL
#define ERA_TOP_BIT 0x80000000U

typedef struct
{
    corely_sntp_callback_t callback;
    void *context;
    bool asked;
} question_t;

static corely_sntp_callback_t heard;
static void *heard_context;
static struct udp_pcb *pcb;
static uint8_t cookie[COOKIE_BYTES];
static uint32_t tries;

static void retry(void *context);

static void stop(void)
{
    sys_untimeout(retry, NULL);
    if (pcb != NULL)
    {
        udp_remove(pcb);
        pcb = NULL;
    }
    heard = NULL;
}

static bool is_answer(const uint8_t packet[PACKET_BYTES])
{
    return ((packet[0] & MODE_MASK) == MODE_SERVER) && ((packet[0] >> LEAP_SHIFT) != LEAP_UNSET) &&
           (packet[STRATUM_AT] > 0U) && (packet[STRATUM_AT] <= STRATUM_MAX) &&
           (memcmp(&packet[ECHO_AT], cookie, sizeof(cookie)) == 0);
}

static int64_t unix_seconds(const uint8_t *at)
{
    uint32_t seconds = ((uint32_t)at[0] << 24U) | ((uint32_t)at[1] << 16U) |
                       ((uint32_t)at[2] << 8U) | (uint32_t)at[3];
    int64_t era = ((seconds & ERA_TOP_BIT) != 0U) ? 0 : ERA_SECONDS;

    return ((int64_t)seconds + era) - SECONDS_1900_TO_1970;
}

static void receive(void *context, struct udp_pcb *from, struct pbuf *data,
                    const ip_addr_t *address, u16_t port)
{
    uint8_t packet[PACKET_BYTES];
    bool whole = pbuf_copy_partial(data, packet, PACKET_BYTES, 0U) == PACKET_BYTES;

    (void)context;
    (void)from;
    (void)address;
    (void)pbuf_free(data);
    if (whole && (port == PORT) && (heard != NULL) && is_answer(packet))
    {
        corely_sntp_callback_t callback = heard;
        stop();
        callback(heard_context, unix_seconds(&packet[SENT_AT]));
    }
}

static void send(const ip_addr_t *address)
{
    struct pbuf *data = pbuf_alloc(PBUF_TRANSPORT, (u16_t)PACKET_BYTES, PBUF_RAM);

    if (data == NULL)
    {
        return;
    }
    uint8_t *packet = (uint8_t *)data->payload;
    memset(packet, 0, PACKET_BYTES);
    packet[0] = CLIENT_V4;
    if (corely_rand_fill(cookie, sizeof(cookie)) == CORELY_OK)
    {
        memcpy(&packet[SENT_AT], cookie, sizeof(cookie));
        (void)udp_sendto(pcb, data, address, (u16_t)PORT);
    }
    (void)pbuf_free(data);
}

static void found(const char *name, const ip_addr_t *address, void *context)
{
    (void)name;
    (void)context;
    if ((address != NULL) && (pcb != NULL))
    {
        send(address);
    }
}

static void try_once(void)
{
    ip_addr_t address;

    tries++;
    if (dns_gethostbyname(SERVER, &address, found, NULL) == ERR_OK)
    {
        send(&address);
    }
    sys_timeout(RETRY_MS, retry, NULL);
}

static void retry(void *context)
{
    (void)context;
    if (tries < TRIES)
    {
        try_once();
    }
    else
    {
        stop();
    }
}

static void ask(void *context)
{
    question_t *question = (question_t *)context;

    stop();
    pcb = udp_new();
    if (pcb == NULL)
    {
        return;
    }
    udp_recv(pcb, receive, NULL);
    heard = question->callback;
    heard_context = question->context;
    question->asked = true;
    tries = 0U;
    try_once();
}

corely_status_t corely_sntp_ask(corely_sntp_callback_t callback, void *context)
{
    question_t question = {.callback = callback, .context = context};

    if (callback == NULL)
    {
        return CORELY_E_INVALID;
    }
    if (esp_netif_init() != ESP_OK)
    {
        return CORELY_E_IO;
    }
    if (tcpip_callback_wait(ask, &question) != ERR_OK)
    {
        return CORELY_E_FULL;
    }
    return question.asked ? CORELY_OK : CORELY_E_FULL;
}
