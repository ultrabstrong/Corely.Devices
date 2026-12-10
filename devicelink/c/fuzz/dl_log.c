#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "corely/dl_log.h"
#include "corely/json.h"
#include "corely/status.h"

#define TOKENS 32U

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size);

static corely_json_token_t tokens[TOKENS];
static char page[DL_LOG_PAGE_MAX];
static char answer[1024];

typedef struct
{
    const uint8_t *data;
    size_t size;
} store_t;

static corely_status_t read_store(void *context, uint32_t position, char *out, size_t length)
{
    const store_t *store = (const store_t *)context;

    if ((position > store->size) || (length > (store->size - position)))
    {
        __builtin_trap();
    }
    memcpy(out, &store->data[position], length);
    return CORELY_OK;
}

static void ask(store_t *store, const char *request, size_t length)
{
    const dl_log_t log = {store, read_store, 0U, (uint32_t)store->size, page};
    corely_json_doc_t doc;
    corely_json_writer_t writer;
    size_t written = 0U;

    if (corely_json_parse(&doc, request, length, tokens, TOKENS) != CORELY_OK)
    {
        return;
    }
    corely_json_writer_init(&writer, answer, sizeof(answer));
    if ((corely_json_begin_object(&writer) != CORELY_OK) ||
        (dl_log_answer(&log, &doc, &writer) != NULL))
    {
        return;
    }
    if ((corely_json_end_object(&writer) != CORELY_OK) ||
        (corely_json_writer_finish(&writer, &written) != CORELY_OK) ||
        (corely_json_validate(answer, written) != CORELY_OK))
    {
        __builtin_trap();
    }
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    static const char every[] = "{\"lines\":60}";
    const char *text = (const char *)data;
    const char *end = memchr(text, '\n', size);
    store_t store = {data, size};

    ask(&store, every, sizeof(every) - 1U);
    if (end != NULL)
    {
        ask(&store, text, (size_t)(end - text));
    }
    return 0;
}
