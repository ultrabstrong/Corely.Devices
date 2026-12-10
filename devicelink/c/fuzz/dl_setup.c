#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "corely/dl_setup.h"
#include "corely/json.h"
#include "corely/status.h"

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size);

static corely_json_token_t tokens[DL_SETUP_TOKENS];
static char kept[DL_SETUP_ANSWER_MAX];
static char loose[DL_SETUP_ANSWER_MAX];
static dl_identity_t identity;
static dl_setup_t setup;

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
    known->key = dl_text_of("Kay64UG8yvCyLhqU000LxzYeUm0L/hLIl5S8kyKWbdc=");
    known->has_now = true;
    known->now = 1765000000;
}

static void renew(bool locked)
{
    static const uint8_t seed[CORELY_SIGN_SEED_BYTES] = {1U};
    static const char *const hosts[] = {"api.example"};
    static const char *const button_only[] = {"wifi"};
    const dl_setup_config_t config = {
        .hooks = {.random = fill, .hello = say_hello, .owner = know_owner},
        .identity = &identity,
        .mac = "28cdc1a700a7",
        .hosts = hosts,
        .host_count = 1U,
        .button_only = button_only,
        .button_only_count = 1U,
        .tokens = tokens,
        .kept = kept,
        .loose = loose,
    };

    if ((dl_identity_init(&identity, seed) != CORELY_OK) ||
        (dl_setup_init(&setup, &config) != CORELY_OK))
    {
        __builtin_trap();
    }
    dl_setup_begin(&setup, locked);
}

static void handle(const char *line, size_t length)
{
    dl_setup_step_t step = dl_setup_handle(&setup, line, length);

    if (step == DL_SETUP_WORKING)
    {
        dl_setup_work(&setup);
        step = dl_setup_finish(&setup);
    }
    if ((step != DL_SETUP_ANSWERED) ||
        (corely_json_validate(setup.answer.data, setup.answer.length) != CORELY_OK))
    {
        __builtin_trap();
    }
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    const char *text = (const char *)data;

    renew((size > 0U) && (data[0] == (uint8_t)' '));
    while (size > 0U)
    {
        const char *end = memchr(text, '\n', size);
        size_t length = (end == NULL) ? size : (size_t)(end - text);
        handle(text, length);
        size_t used = (end == NULL) ? length : (length + 1U);
        text = &text[used];
        size -= used;
    }
    return 0;
}
