#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "corely/dl_link.h"
#include "corely/json.h"
#include "corely/status.h"

#define STEPS_MAX 8U

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size);

static corely_json_token_t tokens[DL_SETUP_TOKENS];
static char kept[DL_SETUP_ANSWER_MAX];
static char loose[DL_SETUP_ANSWER_MAX];
static uint8_t request[DL_LINK_REQUEST_MAX];
static char reply[DL_LINK_REPLY_MAX];
static dl_identity_t identity;
static dl_setup_t setup;
static dl_link_t device;
static uint32_t now;

static corely_status_t fill(void *context, uint8_t *out, size_t length)
{
    (void)context;
    memset(out, 7, length);
    return CORELY_OK;
}

static corely_status_t say_hello(void *context, corely_json_writer_t *answer)
{
    (void)context;
    (void)answer;
    return CORELY_OK;
}

static void know_owner(void *context, dl_nearby_known_t *known)
{
    (void)context;
    known->has_now = true;
}

static void renew(void)
{
    static const uint8_t seed[CORELY_SIGN_SEED_BYTES] = {1U};
    const dl_setup_config_t config = {
        .hooks = {.random = fill, .hello = say_hello, .owner = know_owner},
        .identity = &identity,
        .mac = "28cdc1a700a7",
        .tokens = tokens,
        .kept = kept,
        .loose = loose,
    };
    const dl_link_config_t link = {&setup, request, reply};

    now = 0U;
    if ((dl_identity_init(&identity, seed) != CORELY_OK) ||
        (dl_setup_init(&setup, &config) != CORELY_OK) ||
        (dl_link_init(&device, &link) != CORELY_OK))
    {
        __builtin_trap();
    }
}

static void check_reply(void)
{
    if ((device.reply_length == 0U) || (device.reply_length > sizeof(reply)) ||
        (reply[device.reply_length - 1U] != '\n'))
    {
        __builtin_trap();
    }
}

static void settle(void)
{
    dl_link_step_t step = dl_link_next(&device, now);
    unsigned steps = 0U;

    while (step != DL_LINK_WAIT)
    {
        if (step == DL_LINK_SEND)
        {
            check_reply();
            dl_link_sent(&device);
        }
        if (step == DL_LINK_WORK)
        {
            dl_setup_work(&setup);
            dl_link_worked(&device, now);
        }
        steps++;
        if (steps > STEPS_MAX)
        {
            __builtin_trap();
        }
        step = dl_link_next(&device, now);
    }
    if ((dl_link_wait_ms(&device, now) == 0U) || device.held)
    {
        __builtin_trap();
    }
}

static size_t act(const uint8_t *data, size_t size)
{
    const dl_link_run_t run = {(data[0] & 1U) != 0U, DL_LINK_IDLE_MS};
    size_t length = ((size_t)data[0] >> 1U) % size;

    switch (data[0] % 8U)
    {
        case 0U:
            dl_link_begin(&device, &run, now);
            break;
        case 1U:
            dl_link_connected(&device, now);
            break;
        case 2U:
            dl_link_disconnected(&device);
            break;
        case 3U:
            now += (uint32_t)data[0] * 100U;
            break;
        case 4U:
            dl_link_stop(&device, now);
            break;
        default:
            return 1U + dl_link_feed(&device, now, &data[1], length);
    }
    return 1U;
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    const dl_link_run_t run = {false, DL_LINK_IDLE_MS};
    size_t at = 0U;

    renew();
    dl_link_begin(&device, &run, now);
    dl_link_connected(&device, now);
    while (at < size)
    {
        at += dl_link_feed(&device, now, &data[at], (size - at) / 2U);
        settle();
        if (at < size)
        {
            at += act(&data[at], size - at);
        }
        settle();
    }
    return 0;
}
