#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "conformance.h"
#include "corely/base64.h"
#include "corely/dl_session.h"
#include "corely/status.h"
#include "unity.h"

typedef struct
{
    const char *from;
    unsigned counter;
    const char *plaintext;
    const char *line;
} frame_case_t;

typedef struct
{
    const char *reason;
    unsigned after;
    const char *line;
} dropped_case_t;

#define FRAME(i)                                                                                   \
    {CASE_SEALED_FRAMES_##i##_FROM, CASE_SEALED_FRAMES_##i##_COUNTER,                              \
     CASE_SEALED_FRAMES_##i##_PLAINTEXT, CASE_SEALED_FRAMES_##i##_LINE},
#define DROPPED(i)                                                                                 \
    {CASE_SEALED_DROPPED_##i##_REASON, CASE_SEALED_DROPPED_##i##_AFTER,                            \
     CASE_SEALED_DROPPED_##i##_LINE},

static const frame_case_t frames[] = {CASE_SEALED_FRAMES_EACH(FRAME)};
static const dropped_case_t dropped[] = {CASE_SEALED_DROPPED_EACH(DROPPED)};

static uint8_t seed[32];
static uint8_t secret[32];
static dl_session_hello_t hello;
static dl_session_answer_t answer;
static dl_session_t session;
static dl_session_text_t text;
static uint8_t incoming[DL_SESSION_REPLY_LINE_MAX];
static char outgoing[DL_SESSION_REPLY_LINE_MAX];

static void decode(uint8_t *out, size_t capacity, const char *encoded)
{
    size_t written = 0U;

    TEST_ASSERT_EQUAL(CORELY_OK,
                      corely_base64_decode(out, capacity, encoded, strlen(encoded), &written));
    TEST_ASSERT_EQUAL_size_t(capacity, written);
}

static void use_share(const char *share)
{
    hello.share = share;
    hello.share_length = strlen(share);
}

void setUp(void)
{
    decode(seed, sizeof(seed), CASE_SEALED_DEVICE_SEED);
    decode(secret, sizeof(secret), CASE_SEALED_DEVICE_SECRET);
    hello.seed = seed;
    hello.secret = secret;
    hello.challenge = CASE_SEALED_HELLO_ANSWER_HAS_CHALLENGE;
    use_share(CASE_SEALED_HELLO_REQUEST_SHARE);
    memset(&answer, 0, sizeof(answer));
    memset(&session, 0, sizeof(session));
    TEST_ASSERT_EQUAL(CORELY_OK, dl_session_start(&session, &hello, &answer));
}

void tearDown(void)
{
}

static corely_status_t open_line(const char *line)
{
    size_t length = strlen(line);

    TEST_ASSERT_LESS_OR_EQUAL_size_t(sizeof(incoming), length);
    memcpy(incoming, line, length);
    return dl_session_open(&session, incoming, length, &text);
}

static corely_status_t seal(const char *plaintext, size_t *written)
{
    dl_session_text_t given = {(const uint8_t *)plaintext, strlen(plaintext)};

    return dl_session_seal(&session, &given, outgoing, sizeof(outgoing), written);
}

static void test_the_limits_match_the_conformance_cases(void)
{
    TEST_ASSERT_EQUAL_UINT(CASE_SEALED_LINK, DL_SESSION_LINK);
    TEST_ASSERT_EQUAL_UINT(CASE_SEALED_MAX_REQUEST, DL_SESSION_REQUEST_MAX);
    TEST_ASSERT_EQUAL_UINT(CASE_SEALED_MAX_REPLY, DL_SESSION_REPLY_MAX);
    TEST_ASSERT_EQUAL_UINT(CASE_SEALED_LONGEST_REQUEST_LINE, DL_SESSION_REQUEST_LINE_MAX + 1U);
    TEST_ASSERT_EQUAL_UINT(CASE_SEALED_LONGEST_REPLY_LINE, DL_SESSION_REPLY_LINE_MAX);
}

static void test_hello_answers_the_conformance_share_and_signature(void)
{
    TEST_ASSERT_EQUAL_STRING(CASE_SEALED_HELLO_ANSWER_HAS_SHARE, answer.share);
    TEST_ASSERT_EQUAL_STRING(CASE_SEALED_HELLO_ANSWER_HAS_SESSION, answer.session);
}

static void test_the_keys_match_the_conformance_cases(void)
{
    uint8_t expected[32];

    decode(expected, sizeof(expected), CASE_SEALED_APP_KEY);
    TEST_ASSERT_EQUAL_MEMORY(expected, session.receive_key, sizeof(expected));
    decode(expected, sizeof(expected), CASE_SEALED_DEVICE_KEY);
    TEST_ASSERT_EQUAL_MEMORY(expected, session.send_key, sizeof(expected));
}

static void test_every_conformance_frame_opens_or_seals(void)
{
    for (size_t i = 0U; i < CASE_SEALED_FRAMES_COUNT; i++)
    {
        size_t length = strlen(frames[i].plaintext);
        if (strcmp(frames[i].from, "app") == 0)
        {
            TEST_ASSERT_EQUAL(CORELY_OK, open_line(frames[i].line));
            TEST_ASSERT_EQUAL_size_t(length, text.length);
            TEST_ASSERT_EQUAL_MEMORY(frames[i].plaintext, text.data, length);
            TEST_ASSERT_EQUAL_UINT64(frames[i].counter, session.received);
            continue;
        }
        size_t written = 0U;
        TEST_ASSERT_EQUAL(CORELY_OK, seal(frames[i].plaintext, &written));
        TEST_ASSERT_EQUAL_size_t(strlen(frames[i].line) + 1U, written);
        TEST_ASSERT_EQUAL_MEMORY(frames[i].line, outgoing, written - 1U);
        TEST_ASSERT_EQUAL_CHAR('\n', outgoing[written - 1U]);
        TEST_ASSERT_EQUAL_UINT64(frames[i].counter, session.sent);
    }
}

static void test_every_conformance_dropped_line_ends_the_session(void)
{
    for (size_t i = 0U; i < CASE_SEALED_DROPPED_COUNT; i++)
    {
        TEST_ASSERT_EQUAL(CORELY_OK, dl_session_start(&session, &hello, &answer));
        session.received = dropped[i].after;
        TEST_ASSERT_EQUAL_MESSAGE(CORELY_E_AUTH, open_line(dropped[i].line), dropped[i].reason);
        TEST_ASSERT_FALSE_MESSAGE(session.active, dropped[i].reason);
        TEST_ASSERT_EQUAL(CORELY_E_STATE, open_line(frames[0].line));
    }
}

static void test_a_skipped_counter_is_accepted(void)
{
    TEST_ASSERT_EQUAL(CORELY_OK, open_line(CASE_SEALED_FRAMES_3_LINE));
    TEST_ASSERT_EQUAL(CORELY_E_AUTH, open_line(CASE_SEALED_FRAMES_0_LINE));
}

static void test_an_unusable_share_starts_no_session(void)
{
    use_share(CASE_SEALED_REFUSED_HELLO_0_REQUEST_SHARE);
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, dl_session_start(&session, &hello, &answer));
    TEST_ASSERT_FALSE(session.active);
    use_share(CASE_SEALED_REFUSED_HELLO_1_REQUEST_SHARE);
    TEST_ASSERT_EQUAL(CORELY_E_REFUSED, dl_session_start(&session, &hello, &answer));
    TEST_ASSERT_FALSE(session.active);
    use_share("!aYx7t4b+cmPEgMs3q3Q56B5OY/HhriMyEbsia+FpRo=");
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, dl_session_start(&session, &hello, &answer));
}

static void test_an_ended_session_holds_no_keys(void)
{
    static const uint8_t nothing[32] = {0U};
    size_t written = 0U;

    dl_session_end(&session);
    TEST_ASSERT_EQUAL_MEMORY(nothing, session.receive_key, sizeof(nothing));
    TEST_ASSERT_EQUAL_MEMORY(nothing, session.send_key, sizeof(nothing));
    TEST_ASSERT_EQUAL(CORELY_E_STATE, seal("x", &written));
    TEST_ASSERT_EQUAL(CORELY_E_STATE, open_line("x"));
    dl_session_end(NULL);
}

static void test_the_longest_reply_fills_the_longest_line_and_one_more_is_refused(void)
{
    static uint8_t reply[DL_SESSION_REPLY_MAX + 1U];
    dl_session_text_t given = {reply, DL_SESSION_REPLY_MAX};
    size_t written = 0U;

    memset(reply, 'r', sizeof(reply));
    TEST_ASSERT_EQUAL(CORELY_OK,
                      dl_session_seal(&session, &given, outgoing, sizeof(outgoing), &written));
    TEST_ASSERT_EQUAL_size_t(CASE_SEALED_LONGEST_REPLY_LINE, written);
    TEST_ASSERT_EQUAL(CORELY_E_TOO_LARGE,
                      dl_session_seal(&session, &given, outgoing, sizeof(outgoing) - 1U, &written));
    given.length++;
    TEST_ASSERT_EQUAL(CORELY_E_TOO_LARGE,
                      dl_session_seal(&session, &given, outgoing, sizeof(outgoing), &written));
    TEST_ASSERT_EQUAL_UINT64(1U, session.sent);
}

static void test_a_sealed_reply_opens_on_the_other_side(void)
{
    static const char plaintext[] = "{\"op\":\"status\",\"ok\":true}";
    dl_session_t app;
    size_t written = 0U;

    memcpy(app.receive_key, session.send_key, sizeof(app.receive_key));
    app.received = 0U;
    app.active = true;
    TEST_ASSERT_EQUAL(CORELY_OK, seal(plaintext, &written));
    TEST_ASSERT_EQUAL(CORELY_OK, dl_session_open(&app, (uint8_t *)outgoing, written - 1U, &text));
    TEST_ASSERT_EQUAL_size_t(strlen(plaintext), text.length);
    TEST_ASSERT_EQUAL_MEMORY(plaintext, text.data, text.length);
}

static void test_a_request_over_the_limit_ends_the_session(void)
{
    static uint8_t request[DL_SESSION_REQUEST_MAX + 1U];
    dl_session_text_t given = {request, sizeof(request)};
    size_t written = 0U;

    memcpy(session.send_key, session.receive_key, sizeof(session.send_key));
    TEST_ASSERT_EQUAL(CORELY_OK,
                      dl_session_seal(&session, &given, outgoing, sizeof(outgoing), &written));
    TEST_ASSERT_EQUAL(CORELY_E_TOO_LARGE,
                      dl_session_open(&session, (uint8_t *)outgoing, written - 1U, &text));
    TEST_ASSERT_FALSE(session.active);
    TEST_ASSERT_EQUAL(CORELY_OK, dl_session_start(&session, &hello, &answer));
    memset(incoming, 'A', sizeof(incoming));
    TEST_ASSERT_EQUAL(CORELY_E_TOO_LARGE, dl_session_open(&session, incoming, 720U, &text));
    TEST_ASSERT_FALSE(session.active);
}

static void test_the_last_counter_is_never_used_twice(void)
{
    size_t written = 0U;

    session.sent = UINT64_MAX - 1U;
    TEST_ASSERT_EQUAL(CORELY_OK, seal("x", &written));
    TEST_ASSERT_EQUAL(CORELY_E_STATE, seal("x", &written));
}

static void test_bad_arguments_are_refused(void)
{
    dl_session_hello_t bad = hello;
    dl_session_text_t given = {NULL, 1U};
    size_t written = 0U;

    TEST_ASSERT_EQUAL(CORELY_E_INVALID, dl_session_start(NULL, &hello, &answer));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, dl_session_start(&session, NULL, &answer));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, dl_session_start(&session, &hello, NULL));
    bad.seed = NULL;
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, dl_session_start(&session, &bad, &answer));
    bad = hello;
    bad.secret = NULL;
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, dl_session_start(&session, &bad, &answer));
    bad = hello;
    bad.challenge = NULL;
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, dl_session_start(&session, &bad, &answer));
    bad = hello;
    bad.share = NULL;
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, dl_session_start(&session, &bad, &answer));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, dl_session_open(NULL, incoming, 1U, &text));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, dl_session_open(&session, NULL, 1U, &text));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, dl_session_open(&session, incoming, 1U, NULL));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, dl_session_seal(NULL, &text, outgoing, 64U, &written));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, dl_session_seal(&session, NULL, outgoing, 64U, &written));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, dl_session_seal(&session, &text, NULL, 64U, &written));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, dl_session_seal(&session, &text, outgoing, 64U, NULL));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, dl_session_seal(&session, &given, outgoing, 64U, &written));
    TEST_ASSERT_TRUE(session.active);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_the_limits_match_the_conformance_cases);
    RUN_TEST(test_hello_answers_the_conformance_share_and_signature);
    RUN_TEST(test_the_keys_match_the_conformance_cases);
    RUN_TEST(test_every_conformance_frame_opens_or_seals);
    RUN_TEST(test_every_conformance_dropped_line_ends_the_session);
    RUN_TEST(test_a_skipped_counter_is_accepted);
    RUN_TEST(test_an_unusable_share_starts_no_session);
    RUN_TEST(test_an_ended_session_holds_no_keys);
    RUN_TEST(test_the_longest_reply_fills_the_longest_line_and_one_more_is_refused);
    RUN_TEST(test_a_sealed_reply_opens_on_the_other_side);
    RUN_TEST(test_a_request_over_the_limit_ends_the_session);
    RUN_TEST(test_the_last_counter_is_never_used_twice);
    RUN_TEST(test_bad_arguments_are_refused);
    return UNITY_END();
}
