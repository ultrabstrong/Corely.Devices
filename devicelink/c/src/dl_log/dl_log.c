#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "corely/dl_log.h"
#include "corely/json.h"
#include "corely/status.h"

#define NAME(text) (text), (sizeof(text) - 1U)
#define ROOT 0U
#define CONTROL_LENGTH 6U
#define AROUND_A_LINE 3U

#define AROUND ",\"lines\":[],\"next\":4294967295}"

typedef struct
{
    size_t at;
    size_t length;
} line_t;

typedef struct
{
    size_t limit;
    uint32_t before;
} request_t;

typedef struct
{
    uint32_t from;
    size_t first;
    size_t length;
    size_t room;
    size_t count;
    size_t at;
    line_t lines[DL_LOG_LINES_MAX];
} page_t;

static bool read_number(const corely_json_doc_t *message, const char *name, size_t length,
                        int64_t *number)
{
    size_t value = 0U;

    return (corely_json_find(message, ROOT, name, length, &value) != CORELY_OK) ||
           (corely_json_get_int64(message, value, number) == CORELY_OK);
}

static const char *read_request(const dl_log_t *log, const corely_json_doc_t *message,
                                request_t *request)
{
    int64_t lines = DL_LOG_LINES_DEFAULT;
    int64_t before = (int64_t)log->end;

    if ((!read_number(message, NAME("lines"), &lines)) || (lines < 1) ||
        (lines > (int64_t)DL_LOG_LINES_MAX))
    {
        return "lines must be 1 to 60";
    }
    if ((!read_number(message, NAME("before"), &before)) || (before < 0))
    {
        return "before must be a whole number";
    }
    request->limit = (size_t)lines;
    request->before = (before < (int64_t)log->end) ? (uint32_t)before : log->end;
    return NULL;
}

static void make_readable(char *text, size_t length)
{
    size_t at = 0U;

    while (at < length)
    {
        size_t size = corely_json_utf8_length((const uint8_t *)&text[at], length - at);
        if (size == 0U)
        {
            text[at] = '?';
            size = 1U;
        }
        at += size;
    }
}

static size_t written_length(char symbol)
{
    if ((uint8_t)symbol < 0x20U)
    {
        return CONTROL_LENGTH;
    }
    return ((symbol == '"') || (symbol == '\\')) ? 2U : 1U;
}

static size_t fitting(const char *text, size_t length, size_t room, size_t *used)
{
    size_t at = 0U;

    *used = AROUND_A_LINE;
    while ((at < length) && ((*used + written_length(text[at])) <= room))
    {
        *used += written_length(text[at]);
        at++;
    }
    while ((at > 0U) && (at < length) && (((uint8_t)text[at] & 0xC0U) == 0x80U))
    {
        at--;
    }
    return at;
}

static line_t line_before(const dl_log_t *log, const page_t *page)
{
    line_t line = {page->at, 0U};

    if (log->page[line.at - 1U] == '\n')
    {
        line.at--;
    }
    size_t end = line.at;
    while ((line.at > page->first) && (log->page[line.at - 1U] != '\n'))
    {
        line.at--;
    }
    line.length = end - line.at;
    return line;
}

static void pick_lines(const dl_log_t *log, const request_t *request, page_t *page)
{
    while ((page->count < request->limit) && (page->at > page->first))
    {
        size_t used = 0U;
        line_t line = line_before(log, page);
        if (line.length == 0U)
        {
            page->at = line.at;
            continue;
        }
        size_t fits = fitting(&log->page[line.at], line.length, page->room, &used);
        if ((used > page->room) || ((fits < line.length) && (page->count > 0U)))
        {
            break;
        }
        page->lines[page->count].at = line.at;
        page->lines[page->count].length = fits;
        page->count++;
        page->room -= used;
        page->at = line.at;
    }
}

static corely_status_t load(const dl_log_t *log, const request_t *request, page_t *page)
{
    page->from = request->before;
    if (request->before <= log->start)
    {
        return CORELY_OK;
    }
    uint32_t length = request->before - log->start;
    if (length > DL_LOG_PAGE_MAX)
    {
        length = DL_LOG_PAGE_MAX;
    }
    page->from = request->before - length;
    page->length = length;
    page->at = length;
    corely_status_t status = log->read(log->context, page->from, log->page, length);
    if (status != CORELY_OK)
    {
        return status;
    }
    if (page->from > log->start)
    {
        const char *end = memchr(log->page, '\n', length - 1U);
        page->first = (end == NULL) ? 0U : ((size_t)(end - log->page) + 1U);
    }
    make_readable(&log->page[page->first], length - page->first);
    return CORELY_OK;
}

static void settle(corely_json_writer_t *writer, corely_status_t status)
{
    if (writer->status == CORELY_OK)
    {
        writer->status = status;
    }
}

static void write_page(const dl_log_t *log, const page_t *page, corely_json_writer_t *answer)
{
    uint32_t next = page->from + (uint32_t)page->at;

    settle(answer, corely_json_key(answer, NAME("lines")));
    settle(answer, corely_json_begin_array(answer));
    for (size_t i = page->count; i > 0U; i--)
    {
        const line_t *line = &page->lines[i - 1U];
        settle(answer, corely_json_string(answer, &log->page[line->at], line->length));
    }
    settle(answer, corely_json_end_array(answer));
    settle(answer, corely_json_key(answer, NAME("next")));
    settle(answer,
           (next > log->start) ? corely_json_int(answer, (int64_t)next) : corely_json_null(answer));
}

const char *dl_log_answer(const dl_log_t *log, const corely_json_doc_t *message,
                          corely_json_writer_t *answer)
{
    request_t request;
    page_t page;
    size_t room = answer->capacity - answer->length;

    const char *error = read_request(log, message, &request);
    if (error != NULL)
    {
        return error;
    }
    memset(&page, 0, sizeof(page));
    page.room = (room > sizeof(AROUND)) ? (room - sizeof(AROUND)) : 0U;
    if (load(log, &request, &page) != CORELY_OK)
    {
        return "the log could not be read";
    }
    pick_lines(log, &request, &page);
    write_page(log, &page, answer);
    return NULL;
}
