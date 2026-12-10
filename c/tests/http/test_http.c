#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "corely/http.h"
#include "unity.h"

#define BODY_MAX 32U
#define DATE_MAX 32U
#define HEAD_MAX 512U
#define LONG_LINE 600U
#define MANY_HEADERS 2000U

static uint8_t body[BODY_MAX];
static char date[DATE_MAX];
static char head[HEAD_MAX];
static corely_https_wanted_t wanted;
static corely_https_request_t request;
static corely_http_reader_t reader;
static corely_http_url_t url;
static size_t sunk;
static corely_status_t sink_status;

void setUp(void)
{
    memset(body, 0, sizeof(body));
    memset(date, 'x', sizeof(date));
    wanted = (corely_https_wanted_t){.name = "Date", .out = date, .capacity = sizeof(date)};
    request = (corely_https_request_t){.method = "GET",
                                       .wanted = &wanted,
                                       .wanted_count = 1U,
                                       .out = body,
                                       .capacity = sizeof(body)};
    sunk = 0U;
    sink_status = CORELY_OK;
}

void tearDown(void)
{
}

static corely_status_t sink(void *context, const uint8_t *data, size_t length)
{
    (void)context;
    (void)data;
    sunk += length;
    return sink_status;
}

static corely_status_t feed(const char *text)
{
    return corely_http_reader_feed(&reader, (const uint8_t *)text, strlen(text));
}

static corely_status_t answer_in(const char *text, size_t piece)
{
    size_t length = strlen(text);
    corely_status_t status = CORELY_OK;

    corely_http_reader_start(&reader, &request);
    for (size_t at = 0U; (at < length) && (status == CORELY_OK); at += piece)
    {
        size_t take = ((length - at) < piece) ? (length - at) : piece;
        status = corely_http_reader_feed(&reader, (const uint8_t *)&text[at], take);
    }
    return status;
}

static void expect_body(const char *text, const char *expected)
{
    for (size_t piece = 1U; piece <= strlen(text); piece++)
    {
        memset(body, 0, sizeof(body));
        TEST_ASSERT_EQUAL(CORELY_OK, answer_in(text, piece));
        TEST_ASSERT_TRUE(corely_http_reader_done(&reader));
        TEST_ASSERT_EQUAL(CORELY_OK, corely_http_reader_close(&reader));
        TEST_ASSERT_EQUAL_UINT(strlen(expected), reader.length);
        TEST_ASSERT_EQUAL_STRING(expected, (const char *)body);
    }
}

static void expect_refused(const char *text)
{
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, answer_in(text, strlen(text)));
    TEST_ASSERT_FALSE(corely_http_reader_done(&reader));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, feed("more"));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_http_reader_close(&reader));
}

static void test_a_url_is_split(void)
{
    TEST_ASSERT_EQUAL(CORELY_OK, corely_http_url(&url, "https://api.example.com/v1/x?y=1"));
    TEST_ASSERT_EQUAL_STRING("api.example.com", url.host);
    TEST_ASSERT_EQUAL_UINT16(443U, url.port);
    TEST_ASSERT_EQUAL_STRING("/v1/x?y=1", url.target);
}

static void test_a_url_may_name_a_port_and_no_path(void)
{
    TEST_ASSERT_EQUAL(CORELY_OK, corely_http_url(&url, "https://192.168.1.9:8443"));
    TEST_ASSERT_EQUAL_STRING("192.168.1.9", url.host);
    TEST_ASSERT_EQUAL_UINT16(8443U, url.port);
    TEST_ASSERT_EQUAL_STRING("/", url.target);
}

static void test_a_bad_url_is_refused(void)
{
    static const char *const bad[] = {"",
                                      "http://example.com/",
                                      "https://",
                                      "https:///x",
                                      "https://user@example.com/",
                                      "https://[::1]/",
                                      "https://example.com:/",
                                      "https://example.com:0/",
                                      "https://example.com:65536/",
                                      "https://example.com:99999999999/",
                                      "https://example.com:80x/",
                                      "https://example.com?x",
                                      "https://example.com/a b",
                                      "https://example.com/a\r\nX: y",
                                      "https://example.com/a#b"};

    for (size_t i = 0U; i < (sizeof(bad) / sizeof(bad[0])); i++)
    {
        TEST_ASSERT_EQUAL_MESSAGE(CORELY_E_INVALID, corely_http_url(&url, bad[i]), bad[i]);
    }
}

static void test_a_host_has_a_limit(void)
{
    char text[200] = "https://";

    memset(&text[8], 'a', CORELY_HTTP_HOST_MAX);
    TEST_ASSERT_EQUAL(CORELY_OK, corely_http_url(&url, text));
    memset(&text[8], 'a', CORELY_HTTP_HOST_MAX + 1U);
    TEST_ASSERT_EQUAL(CORELY_E_TOO_LARGE, corely_http_url(&url, text));
}

static void make_head(const char *address, const char *expected)
{
    size_t length = 0U;

    TEST_ASSERT_EQUAL(CORELY_OK, corely_http_url(&url, address));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_http_head(head, sizeof(head), &length, &request, &url));
    TEST_ASSERT_EQUAL_UINT(strlen(expected), length);
    TEST_ASSERT_EQUAL_MEMORY(expected, head, length);
}

static void test_a_head_is_written(void)
{
    make_head("https://example.com/a", "GET /a HTTP/1.1\r\nHost: example.com\r\n"
                                       "Connection: close\r\n\r\n");
}

static void test_a_head_carries_the_headers_the_body_length_and_the_port(void)
{
    static const corely_https_header_t headers[] = {{"X-One", "1"}, {"X-Two", "a b"}};
    static const uint8_t sent[] = "{}";

    request.method = "POST";
    request.headers = headers;
    request.header_count = 2U;
    request.body = sent;
    request.body_length = 2U;
    make_head("https://example.com:8443/a",
              "POST /a HTTP/1.1\r\nHost: example.com:8443\r\nX-One: 1\r\nX-Two: a b\r\n"
              "Content-Length: 2\r\nConnection: close\r\n\r\n");
}

static void test_a_head_refuses_what_would_break_out_of_it(void)
{
    static const corely_https_header_t bad[] = {
        {"", "x"}, {"X:Y", "x"}, {"X Y", "x"}, {"X", "a\r\nY: z"}, {"X\n", "a"}};
    size_t length = 1U;

    TEST_ASSERT_EQUAL(CORELY_OK, corely_http_url(&url, "https://example.com/"));
    request.header_count = 1U;
    for (size_t i = 0U; i < (sizeof(bad) / sizeof(bad[0])); i++)
    {
        request.headers = &bad[i];
        TEST_ASSERT_EQUAL(CORELY_E_INVALID,
                          corely_http_head(head, sizeof(head), &length, &request, &url));
        TEST_ASSERT_EQUAL_UINT(0U, length);
    }
    request.header_count = 0U;
    request.method = "GET /x";
    TEST_ASSERT_EQUAL(CORELY_E_INVALID,
                      corely_http_head(head, sizeof(head), &length, &request, &url));
}

static void test_a_head_never_overflows(void)
{
    static const corely_https_header_t header = {"X-One", "1"};
    static const uint8_t sent[] = "{}";
    size_t full = 0U;
    size_t length = 0U;

    request.headers = &header;
    request.header_count = 1U;
    request.body = sent;
    request.body_length = 2U;
    TEST_ASSERT_EQUAL(CORELY_OK, corely_http_url(&url, "https://example.com:8443/"));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_http_head(head, sizeof(head), &full, &request, &url));
    for (size_t capacity = 0U; capacity < full; capacity++)
    {
        TEST_ASSERT_NOT_EQUAL(CORELY_OK, corely_http_head(head, capacity, &length, &request, &url));
    }
    TEST_ASSERT_EQUAL(CORELY_OK, corely_http_head(head, full, &length, &request, &url));
}

static void test_a_sized_body_is_read(void)
{
    expect_body("HTTP/1.1 200 OK\r\ncontent-length: 5\r\n\r\nhello", "hello");
    TEST_ASSERT_EQUAL_UINT16(200U, reader.code);
}

static void test_bytes_after_the_body_are_ignored(void)
{
    expect_body("HTTP/1.1 200 OK\r\nContent-Length: 5\r\n\r\nhello and more", "hello");
}

static void test_an_empty_body_is_read(void)
{
    expect_body("HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\n\r\n", "");
    TEST_ASSERT_EQUAL_UINT16(404U, reader.code);
}

static void test_a_body_without_a_length_ends_with_the_connection(void)
{
    TEST_ASSERT_EQUAL(CORELY_OK, answer_in("HTTP/1.0 200\n\nhel", 3U));
    TEST_ASSERT_EQUAL(CORELY_OK, feed("lo"));
    TEST_ASSERT_FALSE(corely_http_reader_done(&reader));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_http_reader_close(&reader));
    TEST_ASSERT_TRUE(corely_http_reader_done(&reader));
    TEST_ASSERT_EQUAL_MEMORY("hello", body, 5U);
}

static void test_a_chunked_body_is_read(void)
{
    expect_body("HTTP/1.1 200 OK\r\nTransfer-Encoding: Chunked\r\n\r\n"
                "5\r\nhello\r\n6;x=y\r\n world\r\n0\r\nX-Trailer: 1\r\n\r\n",
                "hello world");
}

static void test_a_bad_chunk_is_refused(void)
{
    expect_refused("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\nzz\r\n");
    expect_refused("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n\r\n");
    expect_refused("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n"
                   "FFFFFFFFFFFFFFFFF\r\n");
    expect_refused("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n2\r\nabc\r\n");
}

static void test_an_interim_answer_is_passed_over(void)
{
    expect_body("HTTP/1.1 100 Continue\r\nContent-Length: 9\r\n\r\n"
                "HTTP/1.1 200 OK\r\nContent-Length: 2\r\n\r\nok",
                "ok");
    TEST_ASSERT_EQUAL_UINT16(200U, reader.code);
}

static void test_an_answer_that_has_no_body_ends_at_its_head(void)
{
    expect_body("HTTP/1.1 204 No Content\r\n\r\n", "");
    expect_body("HTTP/1.1 304 Not Modified\r\nContent-Length: 9\r\n\r\n", "");
    request.method = "HEAD";
    expect_body("HTTP/1.1 200 OK\r\nContent-Length: 9\r\n\r\n", "");
}

static void test_a_wanted_header_is_kept(void)
{
    expect_body("HTTP/1.1 200 OK\r\nDATE: \t Tue, 08 Dec 2026 \r\nContent-Length: 0\r\n\r\n", "");
    TEST_ASSERT_EQUAL_STRING("Tue, 08 Dec 2026", date);
}

static void test_a_wanted_header_that_is_absent_is_empty(void)
{
    expect_body("HTTP/1.1 200 OK\r\nX-Date: 1\r\nContent-Length: 0\r\n\r\n", "");
    TEST_ASSERT_EQUAL_STRING("", date);
}

static void test_a_wanted_header_that_does_not_fit_is_left_out(void)
{
    wanted.capacity = 4U;
    expect_body("HTTP/1.1 200 OK\r\nDate: 1234\r\nContent-Length: 0\r\n\r\n", "");
    TEST_ASSERT_EQUAL_STRING("", date);
    expect_body("HTTP/1.1 200 OK\r\nDate: 123\r\nContent-Length: 0\r\n\r\n", "");
    TEST_ASSERT_EQUAL_STRING("123", date);
}

static void feed_long(const char *name)
{
    char text[LONG_LINE + 1U];

    memset(text, 'a', LONG_LINE);
    text[LONG_LINE] = '\0';
    corely_http_reader_start(&reader, &request);
    TEST_ASSERT_EQUAL(CORELY_OK, feed("HTTP/1.1 200 OK\r\n"));
    TEST_ASSERT_EQUAL(CORELY_OK, feed(name));
    TEST_ASSERT_EQUAL(CORELY_OK, feed(text));
}

static void test_a_long_header_is_passed_over(void)
{
    feed_long("Date: ");
    TEST_ASSERT_EQUAL(CORELY_OK, feed("\r\nContent-Length: 2\r\n\r\nok"));
    TEST_ASSERT_TRUE(corely_http_reader_done(&reader));
    TEST_ASSERT_EQUAL_STRING("", date);
}

static void test_a_long_framing_header_is_refused(void)
{
    feed_long("Content-Length: ");
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, feed("\r\n"));
    feed_long("");
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, feed("\r\n"));
}

static void test_a_bad_status_line_is_refused(void)
{
    expect_refused("HTTP/2 200 OK\r\n");
    expect_refused("HTTP/1.1 20\r\n");
    expect_refused("HTTP/1.1 2000\r\n");
    expect_refused("HTTP/1.1-200 OK\r\n");
    expect_refused("HTTP/1.1 2x0 OK\r\n");
    expect_refused("HTTP/1.1 099 OK\r\n");
    expect_refused("HTTP/1.1 600 OK\r\n");
    expect_refused("HTTP/1.1 101 Switching\r\n");
    expect_refused("\r\n");
}

static void test_a_bad_header_is_refused(void)
{
    expect_refused("HTTP/1.1 200 OK\r\nno colon\r\n");
    expect_refused("HTTP/1.1 200 OK\r\n: x\r\n");
    expect_refused("HTTP/1.1 200 OK\r\nX: y\r\n folded: z\r\n");
    expect_refused("HTTP/1.1 200 OK\r\nContent-Length : 5\r\n");
}

static void test_bad_framing_is_refused(void)
{
    expect_refused("HTTP/1.1 200 OK\r\nContent-Length: five\r\n");
    expect_refused("HTTP/1.1 200 OK\r\nContent-Length: 0x5\r\n");
    expect_refused("HTTP/1.1 200 OK\r\nContent-Length:\r\n");
    expect_refused("HTTP/1.1 200 OK\r\nContent-Length: 99999999999999999999999\r\n");
    expect_refused("HTTP/1.1 200 OK\r\nContent-Length: 5\r\nContent-Length: 6\r\n");
    expect_refused("HTTP/1.1 200 OK\r\nTransfer-Encoding: gzip\r\n");
    expect_refused("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n"
                   "Transfer-Encoding: chunked\r\n");
    expect_refused("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\nContent-Length: 5\r\n\r\n");
}

static void test_a_repeated_length_that_agrees_is_read(void)
{
    expect_body("HTTP/1.1 200 OK\r\nContent-Length: 2\r\nContent-Length: 2\r\n\r\nok", "ok");
}

static void test_an_endless_head_is_refused(void)
{
    corely_status_t status = CORELY_OK;

    corely_http_reader_start(&reader, &request);
    TEST_ASSERT_EQUAL(CORELY_OK, feed("HTTP/1.1 200 OK\r\n"));
    for (size_t i = 0U; (i < MANY_HEADERS) && (status == CORELY_OK); i++)
    {
        status = feed("X-Header: value\r\n");
    }
    TEST_ASSERT_EQUAL(CORELY_E_TOO_LARGE, status);
}

static void test_a_body_may_have_more_chunks_than_a_head_has_bytes(void)
{
    request.sink = sink;
    corely_http_reader_start(&reader, &request);
    TEST_ASSERT_EQUAL(CORELY_OK, feed("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n"));
    for (size_t i = 0U; i < (CORELY_HTTP_HEAD_MAX); i++)
    {
        TEST_ASSERT_EQUAL(CORELY_OK, feed("1\r\nx\r\n"));
    }
    TEST_ASSERT_EQUAL_UINT(CORELY_HTTP_HEAD_MAX, sunk);
}

static void test_a_body_that_does_not_fit_is_refused(void)
{
    request.capacity = 4U;
    TEST_ASSERT_EQUAL(CORELY_E_TOO_LARGE,
                      answer_in("HTTP/1.1 200 OK\r\nContent-Length: 5\r\n\r\nhello", 1U));
    TEST_ASSERT_EQUAL_UINT(4U, reader.length);
}

static void test_a_cut_connection_is_not_an_answer(void)
{
    TEST_ASSERT_EQUAL(CORELY_OK, answer_in("HTTP/1.1 200 OK\r\nContent-Length: 5\r\n\r\nhell", 9U));
    TEST_ASSERT_EQUAL(CORELY_E_NO_LINK, corely_http_reader_close(&reader));
    TEST_ASSERT_EQUAL(CORELY_OK, answer_in("HTTP/1.1 200 OK\r\n", 9U));
    TEST_ASSERT_EQUAL(CORELY_E_NO_LINK, corely_http_reader_close(&reader));
    TEST_ASSERT_EQUAL(
        CORELY_OK,
        answer_in("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n2\r\nok\r\n", 9U));
    TEST_ASSERT_EQUAL(CORELY_E_NO_LINK, corely_http_reader_close(&reader));
}

static void test_a_sink_takes_the_body(void)
{
    request.sink = sink;
    request.out = NULL;
    request.capacity = 0U;
    TEST_ASSERT_EQUAL(CORELY_OK,
                      answer_in("HTTP/1.1 206 Part\r\nContent-Length: 5\r\n\r\nhello", 4U));
    TEST_ASSERT_TRUE(corely_http_reader_done(&reader));
    TEST_ASSERT_EQUAL_UINT(5U, sunk);
    TEST_ASSERT_EQUAL_UINT(5U, reader.length);
}

static void test_a_sink_that_fails_ends_the_answer(void)
{
    request.sink = sink;
    sink_status = CORELY_E_IO;
    TEST_ASSERT_EQUAL(CORELY_E_IO,
                      answer_in("HTTP/1.1 200 OK\r\nContent-Length: 9\r\n\r\nhello", 64U));
    TEST_ASSERT_EQUAL(CORELY_E_IO, feed("more"));
    TEST_ASSERT_EQUAL(CORELY_E_IO, corely_http_reader_close(&reader));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_a_url_is_split);
    RUN_TEST(test_a_url_may_name_a_port_and_no_path);
    RUN_TEST(test_a_bad_url_is_refused);
    RUN_TEST(test_a_host_has_a_limit);
    RUN_TEST(test_a_head_is_written);
    RUN_TEST(test_a_head_carries_the_headers_the_body_length_and_the_port);
    RUN_TEST(test_a_head_refuses_what_would_break_out_of_it);
    RUN_TEST(test_a_head_never_overflows);
    RUN_TEST(test_a_sized_body_is_read);
    RUN_TEST(test_bytes_after_the_body_are_ignored);
    RUN_TEST(test_an_empty_body_is_read);
    RUN_TEST(test_a_body_without_a_length_ends_with_the_connection);
    RUN_TEST(test_a_chunked_body_is_read);
    RUN_TEST(test_a_bad_chunk_is_refused);
    RUN_TEST(test_an_interim_answer_is_passed_over);
    RUN_TEST(test_an_answer_that_has_no_body_ends_at_its_head);
    RUN_TEST(test_a_wanted_header_is_kept);
    RUN_TEST(test_a_wanted_header_that_is_absent_is_empty);
    RUN_TEST(test_a_wanted_header_that_does_not_fit_is_left_out);
    RUN_TEST(test_a_long_header_is_passed_over);
    RUN_TEST(test_a_long_framing_header_is_refused);
    RUN_TEST(test_a_bad_status_line_is_refused);
    RUN_TEST(test_a_bad_header_is_refused);
    RUN_TEST(test_bad_framing_is_refused);
    RUN_TEST(test_a_repeated_length_that_agrees_is_read);
    RUN_TEST(test_an_endless_head_is_refused);
    RUN_TEST(test_a_body_may_have_more_chunks_than_a_head_has_bytes);
    RUN_TEST(test_a_body_that_does_not_fit_is_refused);
    RUN_TEST(test_a_cut_connection_is_not_an_answer);
    RUN_TEST(test_a_sink_takes_the_body);
    RUN_TEST(test_a_sink_that_fails_ends_the_answer);
    return UNITY_END();
}
