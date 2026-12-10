#ifndef CORELY_JSON_H
#define CORELY_JSON_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "corely/status.h"

#ifndef JSMN_HEADER
#define JSMN_HEADER
#endif
#include "jsmn.h"

#define CORELY_JSON_MAX_DEPTH 16U
#define CORELY_JSON_MAX_TEXT 65535U

typedef jsmntok_t corely_json_token_t;

typedef enum
{
    CORELY_JSON_OBJECT,
    CORELY_JSON_ARRAY,
    CORELY_JSON_STRING,
    CORELY_JSON_NUMBER,
    CORELY_JSON_TRUE,
    CORELY_JSON_FALSE,
    CORELY_JSON_NULL
} corely_json_type_t;

typedef struct
{
    const char *text;
    size_t length;
    corely_json_token_t *tokens;
    size_t count;
} corely_json_doc_t;

typedef struct
{
    size_t key;
    size_t value;
} corely_json_pair_t;

typedef struct
{
    char *out;
    size_t capacity;
    size_t length;
    uint8_t depth;
    uint32_t has_item;
    uint32_t in_object;
    bool after_key;
    bool done;
    corely_status_t status;
} corely_json_writer_t;

size_t corely_json_utf8_length(const uint8_t *text, size_t remaining);

CORELY_MUST_CHECK corely_status_t corely_json_validate(const char *text, size_t length);

CORELY_MUST_CHECK corely_status_t corely_json_parse(corely_json_doc_t *doc, const char *text,
                                                    size_t length, corely_json_token_t *tokens,
                                                    size_t capacity);

corely_json_type_t corely_json_type(const corely_json_doc_t *doc, size_t index);

size_t corely_json_size(const corely_json_doc_t *doc, size_t index);

size_t corely_json_skip(const corely_json_doc_t *doc, size_t index);

CORELY_MUST_CHECK corely_status_t corely_json_member(const corely_json_doc_t *doc, size_t object,
                                                     size_t n, corely_json_pair_t *pair);

CORELY_MUST_CHECK corely_status_t corely_json_find(const corely_json_doc_t *doc, size_t object,
                                                   const char *name, size_t name_length,
                                                   size_t *value);

CORELY_MUST_CHECK corely_status_t corely_json_item(const corely_json_doc_t *doc, size_t array,
                                                   size_t n, size_t *item);

CORELY_MUST_CHECK corely_status_t corely_json_get_string(const corely_json_doc_t *doc, size_t index,
                                                         char *out, size_t capacity,
                                                         size_t *length);

CORELY_MUST_CHECK corely_status_t corely_json_get_int64(const corely_json_doc_t *doc, size_t index,
                                                        int64_t *value);

CORELY_MUST_CHECK corely_status_t corely_json_get_milli(const corely_json_doc_t *doc, size_t index,
                                                        int64_t *thousandths);

CORELY_MUST_CHECK corely_status_t corely_json_get_bool(const corely_json_doc_t *doc, size_t index,
                                                       bool *value);

void corely_json_writer_init(corely_json_writer_t *writer, char *out, size_t capacity);

CORELY_MUST_CHECK corely_status_t corely_json_begin_object(corely_json_writer_t *writer);

CORELY_MUST_CHECK corely_status_t corely_json_end_object(corely_json_writer_t *writer);

CORELY_MUST_CHECK corely_status_t corely_json_begin_array(corely_json_writer_t *writer);

CORELY_MUST_CHECK corely_status_t corely_json_end_array(corely_json_writer_t *writer);

CORELY_MUST_CHECK corely_status_t corely_json_key(corely_json_writer_t *writer, const char *name,
                                                  size_t length);

CORELY_MUST_CHECK corely_status_t corely_json_string(corely_json_writer_t *writer,
                                                     const char *value, size_t length);

CORELY_MUST_CHECK corely_status_t corely_json_int(corely_json_writer_t *writer, int64_t value);

CORELY_MUST_CHECK corely_status_t corely_json_milli(corely_json_writer_t *writer,
                                                    int64_t thousandths);

CORELY_MUST_CHECK corely_status_t corely_json_bool(corely_json_writer_t *writer, bool value);

CORELY_MUST_CHECK corely_status_t corely_json_null(corely_json_writer_t *writer);

CORELY_MUST_CHECK corely_status_t corely_json_writer_finish(corely_json_writer_t *writer,
                                                            size_t *length);

#endif
