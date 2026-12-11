#include "network.h"

#include <inttypes.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "corely/emulator.h"
#include "corely/port/https.h"
#include "corely/port/ota.h"
#include "corely/port/sntp.h"
#include "corely/port/wifi.h"
#include "corely/status.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

#define OUT_BYTES 512U
#define NOTE_BYTES 32U
#define TIMEOUT_MS 4000U
#define WAIT_TICKS 30000U
#define BODY "from the board"

extern const char roots_start[] asm("_binary_pinned_pem_start");
extern const char roots_end[] asm("_binary_pinned_pem_end");

static SemaphoreHandle_t linked;
static SemaphoreHandle_t answered;
static uint8_t out[OUT_BYTES + 1U];
static char note[NOTE_BYTES];
static corely_https_result_t result;
static size_t sunk;

static void must(corely_status_t status)
{
    if (status != CORELY_OK)
    {
        printf("failed %s\n", corely_status_name(status));
    }
}

static void on_wifi(void *context, const corely_wifi_event_t *event)
{
    (void)context;
    if (event->signal == CORELY_WIFI_JOINED)
    {
        (void)xSemaphoreGive(linked);
    }
}

void network_start(const char *argument)
{
    const corely_wifi_config_t config = {.callback = on_wifi};
    const corely_wifi_join_t join = {.ssid = CORELY_EMULATOR_SSID,
                                     .ssid_length = sizeof(CORELY_EMULATOR_SSID) - 1U,
                                     .timeout_ms = WAIT_TICKS};
    char address[CORELY_WIFI_IP_MAX + 1U] = "";

    (void)argument;
    linked = xSemaphoreCreateBinary();
    answered = xSemaphoreCreateBinary();
    must(corely_wifi_init(&config));
    must(corely_wifi_join(&join));
    (void)xSemaphoreTake(linked, WAIT_TICKS);
    must(corely_wifi_ip(address));
    printf("net %s\n", address);
    printf("https %s\n",
           corely_status_name(corely_https_init(roots_start, (size_t)(roots_end - roots_start))));
}

void network_heap(const char *argument)
{
    (void)argument;
    printf("heap %" PRIu32 "\n", esp_get_free_heap_size());
}

static void on_time(void *context, int64_t unix_seconds)
{
    (void)context;
    printf("heard %" PRId64 "\n", unix_seconds);
}

void network_time(const char *argument)
{
    (void)argument;
    printf("time %s\n", corely_status_name(corely_sntp_ask(on_time, NULL)));
}

static void on_answer(void *context, const corely_https_result_t *given)
{
    (void)context;
    result = *given;
    (void)xSemaphoreGive(answered);
}

static corely_status_t count_bytes(void *context, const uint8_t *data, size_t length)
{
    (void)context;
    (void)data;
    sunk += length;
    return CORELY_OK;
}

static corely_status_t to_flash(void *context, const uint8_t *data, size_t length)
{
    (void)context;
    sunk += length;
    return corely_ota_write(data, length);
}

static const corely_https_wanted_t wanted[] = {{"X-Note", note, sizeof(note)}};

static corely_https_request_t a_get(const char *url)
{
    return (corely_https_request_t){.method = "GET",
                                    .url = url,
                                    .wanted = wanted,
                                    .wanted_count = 1U,
                                    .out = out,
                                    .capacity = OUT_BYTES,
                                    .callback = on_answer,
                                    .timeout_ms = TIMEOUT_MS};
}

static void perform(const corely_https_request_t *request)
{
    memset(&result, 0, sizeof(result));
    memset(out, 0, sizeof(out));
    memset(note, 0, sizeof(note));
    sunk = 0U;
    corely_status_t status = corely_https_start(request);
    if (status != CORELY_OK)
    {
        printf("answer status=%s at=start\n", corely_status_name(status));
        return;
    }
    (void)xSemaphoreTake(answered, WAIT_TICKS);
    printf("answer status=%s code=%u length=%u note=\"%s\" sunk=%u body=\"%s\"\n",
           corely_status_name(result.status), result.code, (unsigned)result.length, note,
           (unsigned)sunk, (const char *)out);
}

void network_get(const char *argument)
{
    const corely_https_request_t request = a_get(argument);

    perform(&request);
}

void network_public(const char *argument)
{
    corely_https_request_t request = a_get(argument);

    request.public_roots = true;
    perform(&request);
}

void network_post(const char *argument)
{
    const corely_https_header_t header = {"X-From", "board"};
    corely_https_request_t request = a_get(argument);

    request.method = "POST";
    request.headers = &header;
    request.header_count = 1U;
    request.body = (const uint8_t *)BODY;
    request.body_length = sizeof(BODY) - 1U;
    perform(&request);
}

void network_sink(const char *argument)
{
    corely_https_request_t request = a_get(argument);

    request.sink = count_bytes;
    perform(&request);
}

void network_install(const char *argument)
{
    corely_https_request_t request = {0};
    char *url = strchr(argument, ' ');
    uint32_t size = (uint32_t)strtoul(argument, NULL, 10);
    corely_status_t status = corely_ota_begin(size);

    if ((status != CORELY_OK) || (url == NULL))
    {
        printf("install %s\n", corely_status_name(status));
        return;
    }
    request = a_get(&url[1]);
    request.sink = to_flash;
    perform(&request);
    status = corely_ota_finish();
    if (status == CORELY_OK)
    {
        status = corely_ota_try("installed");
    }
    printf("install %s\n", corely_status_name(status));
}

void network_together(const char *argument)
{
    const corely_https_request_t request = a_get(argument);
    corely_status_t first = corely_https_start(&request);
    corely_status_t second = corely_https_start(&request);

    printf("together first=%s second=%s\n", corely_status_name(first), corely_status_name(second));
    (void)xSemaphoreTake(answered, WAIT_TICKS);
    printf("finished %s\n", corely_status_name(result.status));
}
