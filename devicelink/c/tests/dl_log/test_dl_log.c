#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "conformance.h"
#include "corely/dl_log.h"
#include "corely/dl_session.h"
#include "corely/json.h"
#include "corely/status.h"
#include "unity.h"

#define STORE_BYTES 8192U
#define TOKENS 64U

typedef struct
{
    const char *request;
    const char *answer;
    unsigned id;
} page_case_t;

typedef struct
{
    const char *request;
    const char *error;
} refused_case_t;

#define LINE(i) CASE_LOG_PAGES_LOG_##i "\n"
#define PAGE(i)                                                                                    \
    {CASE_LOG_PAGES_PAGES_##i##_REQUEST_JSON, CASE_LOG_PAGES_PAGES_##i##_ANSWER_JSON,              \
     CASE_LOG_PAGES_PAGES_##i##_REQUEST_ID},
#define REFUSED(i)                                                                                 \
    {CASE_LOG_PAGES_REFUSED_##i##_REQUEST_JSON, CASE_LOG_PAGES_REFUSED_##i##_ANSWER_ERROR},

static const char recorded[] = CASE_LOG_PAGES_LOG_EACH(LINE);
static const page_case_t pages[] = {CASE_LOG_PAGES_PAGES_EACH(PAGE)};
static const refused_case_t refused[] = {CASE_LOG_PAGES_REFUSED_EACH(REFUSED)};

static char store[STORE_BYTES];
static uint32_t base;
static char page[DL_LOG_PAGE_MAX];
static char answer[DL_SESSION_REPLY_MAX + 1U];
static corely_json_token_t tokens[TOKENS];
static corely_json_doc_t doc;
static dl_log_t device_log;
static bool broken;

static corely_status_t read_store(void *context, uint32_t position, char *out, size_t length)
{
    (void)context;
    if (broken)
    {
        return CORELY_E_IO;
    }
    TEST_ASSERT_GREATER_OR_EQUAL_UINT32(device_log.start, position);
    TEST_ASSERT_LESS_OR_EQUAL_UINT32(device_log.end, position + (uint32_t)length);
    TEST_ASSERT_LESS_OR_EQUAL_size_t(sizeof(page), length);
    memcpy(out, &store[position - base], length);
    return CORELY_OK;
}

static void use_bytes(const char *text, size_t length)
{
    TEST_ASSERT_LESS_OR_EQUAL_size_t(sizeof(store), length);
    memcpy(store, text, length);
    device_log.start = base;
    device_log.end = base + (uint32_t)length;
}

static void use(const char *text)
{
    use_bytes(text, strlen(text));
}

void setUp(void)
{
    const dl_log_t fresh = {.read = read_store, .page = page};

    broken = false;
    base = 0U;
    device_log = fresh;
}

void tearDown(void)
{
}

static const char *ask(const char *request, unsigned id)
{
    corely_json_writer_t writer;
    size_t length = 0U;

    TEST_ASSERT_EQUAL(CORELY_OK, corely_json_parse(&doc, request, strlen(request), tokens, TOKENS));
    corely_json_writer_init(&writer, answer, DL_SESSION_REPLY_MAX);
    TEST_ASSERT_EQUAL(CORELY_OK, corely_json_begin_object(&writer));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_json_key(&writer, "op", 2U));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_json_string(&writer, "log", 3U));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_json_key(&writer, "ok", 2U));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_json_bool(&writer, true));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_json_key(&writer, "id", 2U));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_json_int(&writer, (int64_t)id));
    const char *error = dl_log_answer(&device_log, &doc, &writer);
    if (error == NULL)
    {
        TEST_ASSERT_EQUAL(CORELY_OK, corely_json_end_object(&writer));
        TEST_ASSERT_EQUAL(CORELY_OK, corely_json_writer_finish(&writer, &length));
    }
    answer[length] = '\0';
    return error;
}

static void assert_answer(const char *expected, const char *request)
{
    TEST_ASSERT_NULL(ask(request, 1U));
    TEST_ASSERT_EQUAL_STRING(expected, answer);
}

static void test_the_limits_match_the_conformance_cases(void)
{
    TEST_ASSERT_EQUAL_UINT(CASE_LOG_PAGES_LINES_DEFAULT, DL_LOG_LINES_DEFAULT);
    TEST_ASSERT_EQUAL_UINT(CASE_LOG_PAGES_LINES_LONGEST, DL_LOG_LINES_MAX);
}

static void test_every_conformance_page_is_answered_as_recorded(void)
{
    use(recorded);
    for (size_t i = 0U; i < (sizeof(pages) / sizeof(pages[0])); i++)
    {
        TEST_ASSERT_NULL(ask(pages[i].request, pages[i].id));
        TEST_ASSERT_EQUAL_STRING(pages[i].answer, answer);
    }
}

static void test_every_conformance_refusal_says_why(void)
{
    use(recorded);
    for (size_t i = 0U; i < (sizeof(refused) / sizeof(refused[0])); i++)
    {
        TEST_ASSERT_EQUAL_STRING(refused[i].error, ask(refused[i].request, 1U));
    }
}

static void test_an_empty_log_has_no_lines(void)
{
    use("");
    assert_answer("{\"op\":\"log\",\"ok\":true,\"id\":1,\"lines\":[],\"next\":null}", "{}");
}

static void test_a_log_that_cannot_be_read_says_so(void)
{
    use("line\n");
    broken = true;
    TEST_ASSERT_EQUAL_STRING("the log could not be read", ask("{}", 1U));
}

static void test_a_position_past_the_end_is_the_end_and_one_before_the_start_is_empty(void)
{
    base = 4000000000U;
    use("one\ntwo\n");
    assert_answer("{\"op\":\"log\",\"ok\":true,\"id\":1,\"lines\":[\"two\"],\"next\":4000000004}",
                  "{\"lines\":1,\"before\":99999999999}");
    assert_answer("{\"op\":\"log\",\"ok\":true,\"id\":1,\"lines\":[\"one\"],\"next\":null}",
                  "{\"before\":4000000004}");
    assert_answer("{\"op\":\"log\",\"ok\":true,\"id\":1,\"lines\":[],\"next\":null}",
                  "{\"before\":3999999999}");
}

static void test_empty_lines_are_left_out(void)
{
    use("\n\none\n\n\ntwo\n\n");
    assert_answer("{\"op\":\"log\",\"ok\":true,\"id\":1,\"lines\":[\"one\",\"two\"],"
                  "\"next\":null}",
                  "{}");
    use("\n\n");
    assert_answer("{\"op\":\"log\",\"ok\":true,\"id\":1,\"lines\":[],\"next\":null}", "{}");
}

static void test_a_line_still_being_written_is_shown(void)
{
    use("one\ntw");
    assert_answer("{\"op\":\"log\",\"ok\":true,\"id\":1,\"lines\":[\"one\",\"tw\"],\"next\":null}",
                  "{}");
}

static void test_bytes_that_are_not_text_are_marked(void)
{
    use("caf\xc3\xa9 \xff\xc3 \x01\n");
    assert_answer("{\"op\":\"log\",\"ok\":true,\"id\":1,\"lines\":[\"caf\xc3\xa9 ?? \\u0001\"],"
                  "\"next\":null}",
                  "{}");
}

static size_t count_and_next(int64_t *next)
{
    size_t value = 0U;

    TEST_ASSERT_EQUAL(CORELY_OK, corely_json_parse(&doc, answer, strlen(answer), tokens, TOKENS));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_json_find(&doc, 0U, "next", 4U, &value));
    if (corely_json_get_int64(&doc, value, next) != CORELY_OK)
    {
        TEST_ASSERT_EQUAL(CORELY_JSON_NULL, corely_json_type(&doc, value));
        *next = -1;
    }
    TEST_ASSERT_EQUAL(CORELY_OK, corely_json_find(&doc, 0U, "lines", 5U, &value));
    return corely_json_size(&doc, value);
}

static unsigned page_through(size_t *total)
{
    char request[] = "{\"lines\":60,\"before\":4000000000}";
    int64_t next = 0;
    unsigned turns = 0U;

    *total = 0U;
    while ((next >= 0) && (turns < 100U))
    {
        TEST_ASSERT_NULL(ask(request, 255U));
        TEST_ASSERT_LESS_OR_EQUAL_size_t(DL_SESSION_REPLY_MAX, strlen(answer));
        size_t lines = count_and_next(&next);
        TEST_ASSERT_GREATER_THAN_size_t(0U, lines);
        *total += lines;
        for (size_t i = 0U; i < 10U; i++)
        {
            int64_t power = 1;
            for (size_t j = i; j < 9U; j++)
            {
                power *= 10;
            }
            request[21U + i] = (char)('0' + ((next / power) % 10));
        }
        if (next >= 0)
        {
            size_t first = 21U;
            while ((first < 30U) && (request[first] == '0'))
            {
                request[first] = ' ';
                first++;
            }
        }
        turns++;
    }
    return turns;
}

static void test_a_whole_log_is_read_page_by_page(void)
{
    size_t total = 0U;

    for (size_t i = 0U; i < 60U; i++)
    {
        memset(&store[i * 100U], (int)('a' + (i % 26U)), 99U);
        store[(i * 100U) + 99U] = '\n';
    }
    device_log.end = 6000U;
    TEST_ASSERT_EQUAL_UINT(7U, page_through(&total));
    TEST_ASSERT_EQUAL_size_t(60U, total);
}

static void test_a_line_too_long_for_a_page_is_cut_and_passed(void)
{
    size_t total = 0U;

    memset(store, '"', 3000U);
    store[2999] = '\n';
    device_log.end = 3000U;
    TEST_ASSERT_EQUAL_UINT(3U, page_through(&total));
    TEST_ASSERT_EQUAL_size_t(3U, total);
}

static void test_a_cut_never_splits_a_letter(void)
{
    for (size_t i = 0U; i < 1022U; i += 2U)
    {
        store[i] = '\xc3';
        store[i + 1U] = '\xa9';
    }
    store[1022] = '\n';
    device_log.end = 1023U;
    for (size_t shift = 0U; shift < 2U; shift++)
    {
        device_log.start = (uint32_t)(2U * shift);
        TEST_ASSERT_NULL(ask("{}", 10U * (unsigned)shift));
        TEST_ASSERT_NULL(memchr(answer, '?', strlen(answer)));
        TEST_ASSERT_EQUAL(CORELY_OK, corely_json_validate(answer, strlen(answer)));
    }
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_the_limits_match_the_conformance_cases);
    RUN_TEST(test_every_conformance_page_is_answered_as_recorded);
    RUN_TEST(test_every_conformance_refusal_says_why);
    RUN_TEST(test_an_empty_log_has_no_lines);
    RUN_TEST(test_a_log_that_cannot_be_read_says_so);
    RUN_TEST(test_a_position_past_the_end_is_the_end_and_one_before_the_start_is_empty);
    RUN_TEST(test_empty_lines_are_left_out);
    RUN_TEST(test_a_line_still_being_written_is_shown);
    RUN_TEST(test_bytes_that_are_not_text_are_marked);
    RUN_TEST(test_a_whole_log_is_read_page_by_page);
    RUN_TEST(test_a_line_too_long_for_a_page_is_cut_and_passed);
    RUN_TEST(test_a_cut_never_splits_a_letter);
    return UNITY_END();
}
