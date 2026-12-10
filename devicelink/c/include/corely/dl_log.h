#ifndef CORELY_DL_LOG_H
#define CORELY_DL_LOG_H

#include <stddef.h>
#include <stdint.h>

#include "corely/json.h"
#include "corely/status.h"

#define DL_LOG_PAGE_MAX 1024U
#define DL_LOG_LINES_MAX 60U
#define DL_LOG_LINES_DEFAULT 30U

typedef corely_status_t (*dl_log_read_t)(void *context, uint32_t position, char *out,
                                         size_t length);

typedef struct
{
    void *context;
    dl_log_read_t read;
    uint32_t start;
    uint32_t end;
    char *page;
} dl_log_t;

const char *dl_log_answer(const dl_log_t *log, const corely_json_doc_t *message,
                          corely_json_writer_t *answer);

#endif
