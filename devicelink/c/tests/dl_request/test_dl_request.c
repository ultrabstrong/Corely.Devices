#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "conformance.h"
#include "corely/base64.h"
#include "corely/dl_request.h"
#include "corely/status.h"
#include "unity.h"

typedef struct
{
    const char *method;
    const char *path;
    const char *settings_id;
    const char *firmware;
    const char *body;
    int64_t time;
    const char *signature;
} signed_case_t;

#define SIGNED(i)                                                                                  \
    {CASE_SIGNED_REQUESTS_##i##_METHOD,      CASE_SIGNED_REQUESTS_##i##_PATH,                      \
     CASE_SIGNED_REQUESTS_##i##_SETTINGS_ID, CASE_SIGNED_REQUESTS_##i##_FIRMWARE,                  \
     CASE_SIGNED_REQUESTS_##i##_BODY,        CASE_SIGNED_REQUESTS_##i##_TIME,                      \
     CASE_SIGNED_REQUESTS_##i##_SIGNATURE},

static const signed_case_t cases[] = {CASE_SIGNED_REQUESTS_EACH(SIGNED)};

static dl_identity_t identity;
static dl_request_t request;
static dl_request_signed_t signed_request;
static char out[64];

static dl_text_t text(const char *value)
{
    dl_text_t made = {value, (value == NULL) ? 0U : strlen(value)};

    return made;
}

static void use_case(const signed_case_t *given)
{
    request.method = text(given->method);
    request.path = text(given->path);
    request.settings_id = text(given->settings_id);
    request.firmware = text(given->firmware);
    request.body = (const uint8_t *)given->body;
    request.body_length = strlen(given->body);
    request.time = given->time;
}

void setUp(void)
{
    uint8_t seed[CORELY_SIGN_SEED_BYTES];
    size_t written = 0U;

    TEST_ASSERT_EQUAL(CORELY_OK,
                      corely_base64_decode(seed, sizeof(seed), CASE_SIGNED_REQUESTS_0_SEED,
                                           strlen(CASE_SIGNED_REQUESTS_0_SEED), &written));
    TEST_ASSERT_EQUAL(CORELY_OK, dl_identity_init(&identity, seed));
    use_case(&cases[0]);
}

void tearDown(void)
{
}

static void test_every_conformance_request_signs_the_same(void)
{
    for (size_t i = 0U; i < CASE_SIGNED_REQUESTS_COUNT; i++)
    {
        use_case(&cases[i]);
        TEST_ASSERT_EQUAL(CORELY_OK, dl_request_sign(&request, &identity, &signed_request));
        TEST_ASSERT_EQUAL_STRING(cases[i].signature, signed_request.signature);
        TEST_ASSERT_EQUAL_STRING("1765000000", signed_request.time);
    }
    TEST_ASSERT_EQUAL_INT(CASE_SIGNED_WINDOW_S, DL_REQUEST_WINDOW_S);
}

static void assert_not_signed(void)
{
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, dl_request_sign(&request, &identity, &signed_request));
    use_case(&cases[0]);
}

static void test_a_field_that_could_forge_a_line_is_refused(void)
{
    request.path = text("/a\nb");
    assert_not_signed();
    request.method = text("PO ST");
    assert_not_signed();
    request.settings_id = text("a\r");
    assert_not_signed();
    request.firmware = text("1.2.3\x7F");
    assert_not_signed();
    request.method = text("");
    assert_not_signed();
    request.path = text("");
    assert_not_signed();
    request.path = (dl_text_t){NULL, 3U};
    assert_not_signed();
    request.time = -1;
    assert_not_signed();
    request.time = (int64_t)UINT32_MAX + 1;
    assert_not_signed();
    request.body = NULL;
    assert_not_signed();
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, dl_request_sign(NULL, &identity, &signed_request));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, dl_request_sign(&request, NULL, &signed_request));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, dl_request_sign(&request, &identity, NULL));
}

static void test_the_last_time_that_fits_is_signed(void)
{
    request.time = UINT32_MAX;
    TEST_ASSERT_EQUAL(CORELY_OK, dl_request_sign(&request, &identity, &signed_request));
    TEST_ASSERT_EQUAL_STRING("4294967295", signed_request.time);
}

static void test_every_header_is_named_from_the_prefix(void)
{
    static const char *const names[DL_HEADER_COUNT] = {
        CASE_REQUEST_HEADERS_0, CASE_REQUEST_HEADERS_1, CASE_REQUEST_HEADERS_2,
        CASE_REQUEST_HEADERS_3, CASE_NEARBY_KEY_HEADER};

    for (int i = 0; i < DL_HEADER_COUNT; i++)
    {
        TEST_ASSERT_EQUAL(
            CORELY_OK, dl_request_header_name(out, sizeof(out), text(CASE_PREFIX), (dl_header_t)i));
        TEST_ASSERT_EQUAL_STRING(names[i], out);
        TEST_ASSERT_TRUE(dl_request_is_header(text(names[i]), (dl_header_t)i, text(CASE_PREFIX)));
    }
    TEST_ASSERT_EQUAL_STRING(CASE_ANSWER_HEADERS_0, names[DL_HEADER_SETTINGS_ID]);
    TEST_ASSERT_EQUAL_STRING(CASE_ANSWER_HEADERS_1, names[DL_HEADER_FIRMWARE]);
}

static void test_a_header_name_must_fit(void)
{
    dl_text_t prefix = text("X-A");

    TEST_ASSERT_EQUAL(CORELY_OK, dl_request_header_name(out, 9U, prefix, DL_HEADER_TIME));
    TEST_ASSERT_EQUAL(CORELY_E_TOO_LARGE, dl_request_header_name(out, 8U, prefix, DL_HEADER_TIME));
    TEST_ASSERT_EQUAL(CORELY_E_TOO_LARGE, dl_request_header_name(out, 3U, prefix, DL_HEADER_TIME));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, dl_request_header_name(NULL, 9U, prefix, DL_HEADER_TIME));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, dl_request_header_name(out, 9U, prefix, DL_HEADER_COUNT));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, dl_request_header_name(out, 9U, text(""), DL_HEADER_TIME));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID,
                      dl_request_header_name(out, 9U, text("X\n"), DL_HEADER_TIME));
}

static void test_a_header_is_known_in_any_case_and_no_other_is(void)
{
    dl_text_t prefix = text("X-A");

    TEST_ASSERT_TRUE(dl_request_is_header(text("x-a-settings-ID"), DL_HEADER_SETTINGS_ID, prefix));
    TEST_ASSERT_FALSE(dl_request_is_header(text("x-b-settings-id"), DL_HEADER_SETTINGS_ID, prefix));
    TEST_ASSERT_FALSE(dl_request_is_header(text("x-a-settings-ix"), DL_HEADER_SETTINGS_ID, prefix));
    TEST_ASSERT_FALSE(dl_request_is_header(text("x-a-firmware"), DL_HEADER_SETTINGS_ID, prefix));
    TEST_ASSERT_FALSE(dl_request_is_header(text("x"), DL_HEADER_SETTINGS_ID, prefix));
    TEST_ASSERT_FALSE(dl_request_is_header(text(NULL), DL_HEADER_TIME, prefix));
    TEST_ASSERT_FALSE(dl_request_is_header(text("x-a-time"), DL_HEADER_TIME, text(NULL)));
    TEST_ASSERT_FALSE(dl_request_is_header(text("x-a-time"), DL_HEADER_COUNT, prefix));
}

static void assert_authority(const char *expected, const char *url)
{
    size_t written = 0U;

    TEST_ASSERT_EQUAL(CORELY_OK, dl_request_authority(out, sizeof(out), text(url), &written));
    TEST_ASSERT_EQUAL_STRING(expected, out);
    TEST_ASSERT_EQUAL_size_t(strlen(expected), written);
}

static void test_authority_is_the_host_and_port_in_lower_case(void)
{
    assert_authority("api.example", "https://API.Example/api/v1");
    assert_authority("localhost:8443", "https://localhost:8443/x");
    assert_authority("h", "https://h");
    assert_authority("h", "https://h?x/y");
    assert_authority("h", "https://h#x");
    assert_authority("user@h", "https://user@h/");
    assert_authority("h", "h/x");
    assert_authority("", "https:///x");
    assert_authority("", "");
}

static void test_an_authority_must_fit(void)
{
    size_t written = 0U;

    TEST_ASSERT_EQUAL(CORELY_OK, dl_request_authority(out, 4U, text("https://abc/"), &written));
    TEST_ASSERT_EQUAL(CORELY_E_TOO_LARGE,
                      dl_request_authority(out, 3U, text("https://abc/"), &written));
    TEST_ASSERT_EQUAL(CORELY_E_TOO_LARGE,
                      dl_request_authority(out, 0U, text("https://"), &written));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, dl_request_authority(NULL, 4U, text("h"), &written));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, dl_request_authority(out, 4U, text(NULL), &written));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, dl_request_authority(out, 4U, text("h"), NULL));
}

static void assert_path(const char *expected, const char *url)
{
    dl_text_t path = dl_request_path(text(url));

    TEST_ASSERT_EQUAL_size_t(strlen(expected), path.length);
    TEST_ASSERT_EQUAL_MEMORY(expected, path.data, path.length);
}

static void test_path_keeps_the_path_and_query(void)
{
    assert_path("/a/b?c=1", "https://h:1/a/b?c=1");
    assert_path("/", "https://h");
    assert_path("/", "https://");
    assert_path("/", NULL);
}

static void assert_date(int64_t expected, const char *value)
{
    int64_t seconds = 0;

    TEST_ASSERT_EQUAL_MESSAGE(CORELY_OK, dl_request_date(text(value), &seconds), value);
    TEST_ASSERT_EQUAL_INT64(expected, seconds);
}

static void test_an_http_date_is_read(void)
{
    assert_date(784111777, "Sun, 06 Nov 1994 08:49:37 GMT");
    assert_date(0, "Thu, 01 Jan 1970 00:00:00 GMT");
    assert_date(951782400, "Tue, 29 Feb 2000 00:00:00 GMT");
    assert_date(951868800, "Wed, 01 Mar 2000 00:00:00 GMT");
    assert_date(1830297599, "Fri, 31 Dec 2027 23:59:59 GMT");
    assert_date(4294967295, "Sun, 07 Feb 2106 06:28:15 GMT");
    assert_date(1483228800, "Sat, 31 Dec 2016 23:59:60 GMT");
}

static void test_anything_else_is_not_a_date(void)
{
    static const char *const bad[] = {"Sun, 06 Nov 1994 08:49:37 PST",
                                      "garbage",
                                      "",
                                      "Sun, 06 Foo 1994 08:49:37 GMT",
                                      "Sun, 31 Nov 1994 08:49:37 GMT",
                                      "Tue, 29 Feb 2100 00:00:00 GMT",
                                      "Mon, 29 Feb 2027 00:00:00 GMT",
                                      "Sun, 00 Nov 1994 08:49:37 GMT",
                                      "Sun, 06 Nov 1969 08:49:37 GMT",
                                      "Sun, 06 Nov 1994 24:49:37 GMT",
                                      "Sun, 06 Nov 1994 08:60:37 GMT",
                                      "Sun, 06 Nov 1994 08:49:61 GMT",
                                      "Sun, 6  Nov 1994 08:49:37 GMT",
                                      "Sun, 06-Nov-1994 08:49:37 GMT",
                                      "Sun, 06 Nov 1994 08:49:37 GMT "};
    int64_t seconds = 0;

    for (size_t i = 0U; i < (sizeof(bad) / sizeof(bad[0])); i++)
    {
        TEST_ASSERT_EQUAL_MESSAGE(CORELY_E_INVALID, dl_request_date(text(bad[i]), &seconds),
                                  bad[i]);
    }
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, dl_request_date(text(NULL), &seconds));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID,
                      dl_request_date(text("Sun, 06 Nov 1994 08:49:37 GMT"), NULL));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_every_conformance_request_signs_the_same);
    RUN_TEST(test_a_field_that_could_forge_a_line_is_refused);
    RUN_TEST(test_the_last_time_that_fits_is_signed);
    RUN_TEST(test_every_header_is_named_from_the_prefix);
    RUN_TEST(test_a_header_name_must_fit);
    RUN_TEST(test_a_header_is_known_in_any_case_and_no_other_is);
    RUN_TEST(test_authority_is_the_host_and_port_in_lower_case);
    RUN_TEST(test_an_authority_must_fit);
    RUN_TEST(test_path_keeps_the_path_and_query);
    RUN_TEST(test_an_http_date_is_read);
    RUN_TEST(test_anything_else_is_not_a_date);
    return UNITY_END();
}
