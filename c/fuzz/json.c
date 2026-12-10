#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "corely/json.h"

#define TOKENS 320U
#define TEXT 512U

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size);

static corely_json_token_t tokens[TOKENS];
static char text[TEXT];
static char written[(TEXT * 6U) + 2U];

static void walk(const corely_json_doc_t *doc)
{
    size_t length = 0U;
    size_t value = 0U;
    int64_t number = 0;
    bool flag = false;

    for (size_t i = 0U; i < doc->count; i++)
    {
        (void)corely_json_size(doc, i);
        (void)corely_json_skip(doc, i);
        (void)corely_json_get_string(doc, i, text, sizeof(text), &length);
        (void)corely_json_get_int64(doc, i, &number);
        (void)corely_json_get_milli(doc, i, &number);
        (void)corely_json_get_bool(doc, i, &flag);
        (void)corely_json_find(doc, i, "op", 2U, &value);
        (void)corely_json_item(doc, i, 1U, &value);
    }
}

static void round_trip(const uint8_t *data, size_t size)
{
    corely_json_writer_t writer;
    corely_json_doc_t doc;
    size_t length = 0U;
    size_t decoded = 0U;

    if (size > TEXT)
    {
        return;
    }
    corely_json_writer_init(&writer, written, sizeof(written));
    if ((corely_json_string(&writer, (const char *)data, size) != CORELY_OK) ||
        (corely_json_writer_finish(&writer, &length) != CORELY_OK))
    {
        return;
    }
    if ((corely_json_parse(&doc, written, length, tokens, TOKENS) != CORELY_OK) ||
        (corely_json_get_string(&doc, 0U, text, sizeof(text), &decoded) != CORELY_OK) ||
        (decoded != size) || (memcmp(text, data, size) != 0))
    {
        __builtin_trap();
    }
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    corely_json_doc_t doc;

    if (corely_json_parse(&doc, (const char *)data, size, tokens, TOKENS) == CORELY_OK)
    {
        walk(&doc);
    }
    round_trip(data, size);
    return 0;
}
