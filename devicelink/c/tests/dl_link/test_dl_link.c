#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "conformance.h"
#include "corely/base64.h"
#include "corely/dl_link.h"
#include "corely/json.h"
#include "corely/status.h"
#include "unity.h"

#define SECOND 1000U
#define DONE_ANSWER "{\"op\":\"done\",\"ok\":true}\n"
#define GARBLED "{\"op\":null,\"ok\":false,\"error\":\"not a JSON object\"}\n"
#define UNKNOWN "{\"op\":\"x\",\"ok\":false,\"error\":\"unknown op\"}\n"
#define STATUS_ANSWER "{\"op\":\"status\",\"ok\":true,\"id\":2}"
#define CHALLENGE CASE_NEARBY_PASS_CHALLENGE

static corely_json_token_t tokens[DL_SETUP_TOKENS];
static char kept[DL_SETUP_ANSWER_MAX];
static char loose[DL_SETUP_ANSWER_MAX];
static uint8_t request[DL_LINK_REQUEST_MAX];
static char reply[DL_LINK_REPLY_MAX];
static dl_identity_t identity;
static dl_setup_t setup;
static dl_link_t device;
static dl_session_t app;
static uint8_t secret[32];
static uint32_t now;
static unsigned runs;

static const dl_link_run_t button_run = {false, DL_LINK_IDLE_MS};
static const dl_link_run_t locked_run = {true, DL_LINK_IDLE_MS};

static void decode(uint8_t *out, size_t length, const char *text)
{
    size_t written = 0U;

    TEST_ASSERT_EQUAL(CORELY_OK, corely_base64_decode(out, length, text, strlen(text), &written));
    TEST_ASSERT_EQUAL_size_t(length, written);
}

static unsigned nibble(char symbol)
{
    return (unsigned)((symbol <= '9') ? (symbol - '0') : ((symbol - 'a') + 10));
}

static corely_status_t give_random(void *context, uint8_t *out, size_t length)
{
    static const char hex[] = CHALLENGE;

    (void)context;
    if (length == sizeof(secret))
    {
        memcpy(out, secret, length);
        return CORELY_OK;
    }
    for (size_t i = 0U; i < length; i++)
    {
        out[i] = (uint8_t)((nibble(hex[2U * i]) * 16U) + nibble(hex[(2U * i) + 1U]));
    }
    return CORELY_OK;
}

static corely_status_t say_hello(void *context, corely_json_writer_t *writer)
{
    (void)context;
    (void)writer;
    return CORELY_OK;
}

static void know_owner(void *context, dl_nearby_known_t *known)
{
    (void)context;
    known->key = dl_text_of(CASE_NEARBY_PASS_PUBLIC_KEY);
    known->has_now = true;
    known->now = CASE_NEARBY_PASS_NOW;
}

static const char *run_status(void *context, const corely_json_doc_t *message,
                              corely_json_writer_t *answer)
{
    (void)context;
    (void)message;
    (void)answer;
    runs++;
    return NULL;
}

static const dl_setup_op_t ops[] = {{"status", run_status}};

static void make_setup(void)
{
    uint8_t seed[CORELY_SIGN_SEED_BYTES];
    const dl_setup_config_t config = {
        .hooks = {.random = give_random, .hello = say_hello, .owner = know_owner},
        .identity = &identity,
        .mac = CASE_NEARBY_PASS_MAC,
        .ops = ops,
        .op_count = 1U,
        .tokens = tokens,
        .kept = kept,
        .loose = loose,
    };

    decode(seed, sizeof(seed), CASE_SEALED_DEVICE_SEED);
    decode(secret, sizeof(secret), CASE_SEALED_DEVICE_SECRET);
    TEST_ASSERT_EQUAL(CORELY_OK, dl_identity_init(&identity, seed));
    TEST_ASSERT_EQUAL(CORELY_OK, dl_setup_init(&setup, &config));
}

void setUp(void)
{
    const dl_link_config_t config = {&setup, request, reply};

    now = UINT32_MAX - 5000U;
    runs = 0U;
    memset(&app, 0, sizeof(app));
    make_setup();
    TEST_ASSERT_EQUAL(CORELY_OK, dl_link_init(&device, &config));
}

void tearDown(void)
{
}

static dl_link_step_t next(void)
{
    return dl_link_next(&device, now);
}

static size_t feed(const char *text)
{
    return dl_link_feed(&device, now, (const uint8_t *)text, strlen(text));
}

static void assert_quiet(void)
{
    TEST_ASSERT_EQUAL(DL_LINK_WAIT, next());
}

static void assert_reply(const char *expected)
{
    TEST_ASSERT_EQUAL_size_t(strlen(expected), device.reply_length);
    TEST_ASSERT_EQUAL_MEMORY(expected, reply, device.reply_length);
}

static void start(const dl_link_run_t *run)
{
    dl_link_begin(&device, run, now);
    dl_link_connected(&device, now);
    assert_quiet();
}

static void say(const char *text)
{
    TEST_ASSERT_EQUAL_size_t(strlen(text), feed(text));
    dl_link_step_t step = next();
    if (step == DL_LINK_WORK)
    {
        assert_quiet();
        dl_setup_work(&setup);
        dl_link_worked(&device, now);
        step = next();
    }
    TEST_ASSERT_EQUAL(DL_LINK_SEND, step);
    assert_quiet();
}

static void ask(const char *text)
{
    say(text);
    dl_link_sent(&device);
}

static void seal_session(void)
{
    size_t at = 0U;
    static const char mark[] = "\"session\":\"";

    ask(CASE_SEALED_HELLO_REQUEST_JSON "\n");
    TEST_ASSERT_TRUE(setup.session.active);
    while (((at + sizeof(mark)) < device.reply_length) &&
           (memcmp(&reply[at], mark, sizeof(mark) - 1U) != 0))
    {
        at++;
    }
    TEST_ASSERT_LESS_THAN_size_t(device.reply_length, at + sizeof(mark));
    memcpy(app.receive_key, setup.session.send_key, sizeof(app.receive_key));
    memcpy(app.send_key, setup.session.receive_key, sizeof(app.send_key));
    app.active = true;
}

static const char *sealed(const char *plaintext)
{
    static char line[DL_SESSION_REPLY_LINE_MAX + 1U];
    size_t written = 0U;
    dl_session_text_t text = {(const uint8_t *)plaintext, strlen(plaintext)};

    TEST_ASSERT_EQUAL(CORELY_OK,
                      dl_session_seal(&app, &text, line, DL_SESSION_REPLY_LINE_MAX, &written));
    line[written] = '\0';
    return line;
}

static void assert_sealed_reply(const char *expected)
{
    static uint8_t line[DL_LINK_REPLY_MAX];
    dl_session_text_t text;

    TEST_ASSERT_EQUAL_CHAR('\n', reply[device.reply_length - 1U]);
    memcpy(line, reply, device.reply_length);
    TEST_ASSERT_EQUAL(CORELY_OK, dl_session_open(&app, line, device.reply_length - 1U, &text));
    TEST_ASSERT_EQUAL_size_t(strlen(expected), text.length);
    TEST_ASSERT_EQUAL_MEMORY(expected, text.data, text.length);
}

static void assert_dropped(void)
{
    TEST_ASSERT_EQUAL(DL_LINK_DROP, next());
    assert_quiet();
    TEST_ASSERT_FALSE(setup.session.active);
    TEST_ASSERT_EQUAL_size_t(4U, feed("{}\n\n"));
    assert_quiet();
    dl_link_disconnected(&device);
    assert_quiet();
}

static void test_the_times_match_the_conformance_cases(void)
{
    TEST_ASSERT_EQUAL_UINT32(CASE_SETUP_TIMING_S_IDLE * SECOND, DL_LINK_IDLE_MS);
    TEST_ASSERT_EQUAL_UINT32(CASE_SETUP_TIMING_S_CONNECTED_IDLE * SECOND,
                             DL_LINK_CONNECTED_IDLE_MS);
    TEST_ASSERT_EQUAL_UINT32(CASE_SETUP_TIMING_S_MAX * SECOND, DL_LINK_MAX_MS);
    TEST_ASSERT_EQUAL_UINT32(CASE_REQUEST_IDS_LOCKED_CONNECTION_S * SECOND, DL_LINK_LOCKED_MS);
}

static void test_init_refuses_a_missing_part(void)
{
    dl_link_config_t config = {&setup, request, reply};

    TEST_ASSERT_EQUAL(CORELY_E_INVALID, dl_link_init(NULL, &config));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, dl_link_init(&device, NULL));
    config.setup = NULL;
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, dl_link_init(&device, &config));
    config.setup = &setup;
    config.request = NULL;
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, dl_link_init(&device, &config));
    config.request = request;
    config.reply = NULL;
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, dl_link_init(&device, &config));
}

static void test_a_line_in_pieces_is_answered_with_a_line(void)
{
    start(&button_run);
    TEST_ASSERT_EQUAL_size_t(8U, feed("{\"op\":\"d"));
    assert_quiet();
    say("one\"}\n");
    assert_reply(DONE_ANSWER);
}

static void test_the_next_line_waits_until_the_answer_is_sent(void)
{
    const char *two = "{\"op\":\"x\"}\n{\"op\":\"y\"}\n";

    start(&button_run);
    TEST_ASSERT_EQUAL_size_t(11U, feed(two));
    TEST_ASSERT_EQUAL_size_t(0U, feed(&two[11]));
    TEST_ASSERT_EQUAL(DL_LINK_SEND, next());
    assert_reply(UNKNOWN);
    TEST_ASSERT_EQUAL_size_t(11U, feed(&two[11]));
    assert_quiet();
    assert_reply(UNKNOWN);
    dl_link_sent(&device);
    TEST_ASSERT_EQUAL(DL_LINK_SEND, next());
    assert_reply("{\"op\":\"y\",\"ok\":false,\"error\":\"unknown op\"}\n");
}

static void test_an_unsealed_line_holds_at_most_512_bytes(void)
{
    static char line[515];

    start(&button_run);
    memset(line, ' ', sizeof(line));
    memcpy(line, "{\"op\":\"x\"}", 10U);
    line[512] = '\n';
    line[513] = '\0';
    ask(line);
    assert_reply(UNKNOWN);
    line[512] = ' ';
    line[513] = '\n';
    line[514] = '\0';
    ask(line);
    assert_reply(GARBLED);
}

static void test_a_line_longer_than_any_is_garbled_and_the_next_is_not(void)
{
    static char line[DL_LINK_REQUEST_MAX + 10U];

    start(&button_run);
    memset(line, ' ', sizeof(line));
    line[sizeof(line) - 2U] = '\n';
    line[sizeof(line) - 1U] = '\0';
    ask(line);
    assert_reply(GARBLED);
    ask("{\"op\":\"x\"}\n");
    assert_reply(UNKNOWN);
}

static void test_a_sealed_line_is_answered_with_a_sealed_line(void)
{
    start(&button_run);
    seal_session();
    ask(sealed("{\"op\":\"status\",\"id\":2}"));
    assert_sealed_reply(STATUS_ANSWER);
    ask(sealed("{\"op\":\"status\",\"id\":2}"));
    assert_sealed_reply(STATUS_ANSWER);
    TEST_ASSERT_EQUAL_UINT(1U, runs);
    ask(sealed("nonsense"));
    assert_sealed_reply("{\"op\":null,\"ok\":false,\"error\":\"not a JSON object\"}");
}

static void test_the_longest_sealed_line_is_answered(void)
{
    static char plaintext[DL_SESSION_REQUEST_MAX + 1U];

    start(&button_run);
    seal_session();
    memset(plaintext, ' ', DL_SESSION_REQUEST_MAX);
    memcpy(plaintext, "{\"op\":\"status\",\"id\":2}", 22U);
    ask(sealed(plaintext));
    assert_sealed_reply(STATUS_ANSWER);
}

static void test_a_pass_inside_a_session_is_answered_sealed(void)
{
    start(&locked_run);
    seal_session();
    ask(sealed("{\"op\":\"nearby\",\"pass\":{\"mac\":\"" CASE_NEARBY_PASS_MAC
               "\",\"challenge\":\"" CHALLENGE
               "\",\"expires\":1765000300,\"signature\":\"" CASE_NEARBY_PASS_SIGNATURE "\"}}"));
    assert_sealed_reply("{\"op\":\"nearby\",\"ok\":true}");
    TEST_ASSERT_FALSE(setup.locked);
}

static void test_a_line_that_does_not_open_drops_the_connection(void)
{
    start(&button_run);
    seal_session();
    TEST_ASSERT_EQUAL_size_t(22U, feed("{\"op\":\"status\",\"id\":2}"));
    TEST_ASSERT_EQUAL_size_t(1U, feed("\n"));
    assert_dropped();
    TEST_ASSERT_EQUAL_UINT(0U, runs);
}

static void test_a_sealed_line_that_is_too_long_drops_the_connection(void)
{
    static char line[DL_LINK_REQUEST_MAX + 3U];

    start(&button_run);
    seal_session();
    memset(line, 'A', sizeof(line));
    line[sizeof(line) - 2U] = '\n';
    line[sizeof(line) - 1U] = '\0';
    TEST_ASSERT_EQUAL_size_t(strlen(line), feed(line));
    assert_dropped();
}

static void test_a_session_that_can_seal_no_more_drops_the_connection(void)
{
    start(&button_run);
    seal_session();
    setup.session.sent = UINT64_MAX;
    (void)feed(sealed("{\"op\":\"status\",\"id\":2}"));
    assert_dropped();
}

static void test_a_new_connection_starts_unsealed_and_forgets_half_a_line(void)
{
    start(&button_run);
    seal_session();
    (void)feed("half a line");
    dl_link_disconnected(&device);
    TEST_ASSERT_EQUAL_size_t(4U, feed("lost"));
    dl_link_connected(&device, now);
    ask("{\"op\":\"x\"}\n");
    assert_reply(UNKNOWN);
}

static void test_a_drop_while_working_answers_nobody(void)
{
    start(&button_run);
    (void)feed(CASE_SEALED_HELLO_REQUEST_JSON "\n");
    TEST_ASSERT_EQUAL(DL_LINK_WORK, next());
    dl_link_disconnected(&device);
    dl_link_connected(&device, now);
    TEST_ASSERT_EQUAL_size_t(11U, feed("{\"op\":\"x\"}\n"));
    assert_quiet();
    dl_setup_work(&setup);
    dl_link_worked(&device, now);
    TEST_ASSERT_EQUAL(DL_LINK_SEND, next());
    assert_reply(UNKNOWN);
    dl_link_worked(&device, now);
    dl_link_sent(&device);
    assert_quiet();
}

static void test_work_that_finishes_while_dropping_answers_nobody(void)
{
    start(&locked_run);
    (void)feed(CASE_SEALED_HELLO_REQUEST_JSON "\n");
    TEST_ASSERT_EQUAL(DL_LINK_WORK, next());
    now += DL_LINK_LOCKED_MS;
    TEST_ASSERT_EQUAL(DL_LINK_DROP, next());
    dl_setup_work(&setup);
    dl_link_worked(&device, now);
    assert_quiet();
    TEST_ASSERT_FALSE(setup.session.active);
}

static void test_done_ends_the_run_once_its_answer_is_sent(void)
{
    start(&button_run);
    say("{\"op\":\"done\"}\n");
    assert_quiet();
    TEST_ASSERT_EQUAL_UINT32(DL_LINK_ENDING_MS, dl_link_wait_ms(&device, now));
    dl_link_sent(&device);
    TEST_ASSERT_EQUAL_UINT32(0U, dl_link_wait_ms(&device, now));
    TEST_ASSERT_EQUAL(DL_LINK_DROP, next());
    assert_quiet();
    TEST_ASSERT_EQUAL_UINT32(DL_LINK_DROP_MS, dl_link_wait_ms(&device, now));
    dl_link_disconnected(&device);
    TEST_ASSERT_EQUAL(DL_LINK_ENDED, next());
    TEST_ASSERT_TRUE(setup.finished);
    TEST_ASSERT_EQUAL(DL_LINK_CLOSED, device.phase);
    assert_quiet();
    TEST_ASSERT_EQUAL_UINT32(DL_LINK_FOREVER, dl_link_wait_ms(&device, now));
}

static void test_an_ending_run_waits_for_neither_the_answer_nor_the_drop_for_long(void)
{
    start(&button_run);
    say("{\"op\":\"cancel\"}\n");
    now += DL_LINK_ENDING_MS - 1U;
    assert_quiet();
    now += 1U;
    TEST_ASSERT_EQUAL(DL_LINK_DROP, next());
    now += DL_LINK_DROP_MS - 1U;
    assert_quiet();
    now += 1U;
    TEST_ASSERT_EQUAL(DL_LINK_ENDED, next());
    TEST_ASSERT_EQUAL_size_t(3U, feed("{}\n"));
    assert_quiet();
    dl_link_disconnected(&device);
    assert_quiet();
}

static void test_a_message_while_ending_is_refused(void)
{
    start(&button_run);
    say("{\"op\":\"done\"}\n");
    TEST_ASSERT_EQUAL_size_t(11U, feed("{\"op\":\"x\"}\n"));
    assert_quiet();
    dl_link_sent(&device);
    TEST_ASSERT_EQUAL(DL_LINK_SEND, next());
    assert_reply("{\"op\":\"x\",\"ok\":false,\"error\":\"" CASE_NEARBY_PASS_ENDING_ERROR "\"}\n");
}

static void test_a_run_ends_after_a_minute_with_nobody_connected(void)
{
    dl_link_begin(&device, &button_run, now);
    TEST_ASSERT_EQUAL_UINT32(DL_LINK_IDLE_MS, dl_link_wait_ms(&device, now));
    now += DL_LINK_IDLE_MS - 1U;
    assert_quiet();
    now += 1U;
    TEST_ASSERT_EQUAL(DL_LINK_ENDED, next());
    TEST_ASSERT_FALSE(setup.finished);
}

static void test_a_quiet_phone_holds_a_run_for_three_minutes(void)
{
    start(&button_run);
    TEST_ASSERT_EQUAL_UINT32(DL_LINK_CONNECTED_IDLE_MS, dl_link_wait_ms(&device, now));
    now += DL_LINK_CONNECTED_IDLE_MS - 1U;
    assert_quiet();
    now += 1U;
    TEST_ASSERT_EQUAL(DL_LINK_DROP, next());
}

static void test_a_longer_idle_time_holds_for_a_connected_phone_too(void)
{
    const dl_link_run_t patient = {false, DL_LINK_CONNECTED_IDLE_MS + SECOND};

    start(&patient);
    TEST_ASSERT_EQUAL_UINT32(DL_LINK_CONNECTED_IDLE_MS + SECOND, dl_link_wait_ms(&device, now));
}

static void test_messages_keep_a_run_open_but_never_past_ten_minutes(void)
{
    start(&button_run);
    for (unsigned minute = 2U; minute < 10U; minute += 2U)
    {
        now += 120U * SECOND;
        ask("{\"op\":\"x\"}\n");
    }
    now += (120U * SECOND) - 1U;
    ask("{\"op\":\"x\"}\n");
    now += 1U;
    TEST_ASSERT_EQUAL(DL_LINK_DROP, next());
    dl_link_disconnected(&device);
    TEST_ASSERT_EQUAL(DL_LINK_ENDED, next());
}

static void test_a_locked_connection_is_dropped_after_half_a_minute(void)
{
    start(&locked_run);
    now += 10U * SECOND;
    ask("{\"op\":\"hello\"}\n");
    TEST_ASSERT_EQUAL_UINT32(20U * SECOND, dl_link_wait_ms(&device, now));
    now += 20U * SECOND;
    assert_dropped();
    TEST_ASSERT_EQUAL(DL_LINK_OPEN, device.phase);
    dl_link_connected(&device, now);
    ask("{\"op\":\"done\"}\n");
}

static void test_a_stopped_run_ends(void)
{
    dl_link_stop(&device, now);
    assert_quiet();
    start(&button_run);
    dl_link_stop(&device, now);
    TEST_ASSERT_EQUAL(DL_LINK_DROP, next());
    dl_link_stop(&device, now);
    dl_link_disconnected(&device);
    TEST_ASSERT_EQUAL(DL_LINK_ENDED, next());
}

static void test_a_phone_that_connects_outside_a_run_is_dropped(void)
{
    dl_link_connected(&device, now);
    assert_dropped();
}

static void test_a_phone_still_there_when_a_run_begins_is_dropped(void)
{
    dl_link_connected(&device, now);
    TEST_ASSERT_EQUAL(DL_LINK_DROP, next());
    dl_link_begin(&device, &button_run, now);
    assert_dropped();
    dl_link_connected(&device, now);
    ask("{\"op\":\"x\"}\n");
    assert_reply(UNKNOWN);
}

static void test_a_request_is_wiped_once_it_is_read(void)
{
    static const uint8_t nothing[DL_LINK_REQUEST_MAX] = {0U};

    start(&button_run);
    ask("{\"op\":\"wifi\",\"ssid\":\"home\",\"password\":\"secret\"}\n");
    TEST_ASSERT_EQUAL_MEMORY(nothing, request, sizeof(nothing));
}

static void test_no_data_feeds_nothing(void)
{
    start(&button_run);
    TEST_ASSERT_EQUAL_size_t(0U, dl_link_feed(&device, now, NULL, 4U));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_the_times_match_the_conformance_cases);
    RUN_TEST(test_init_refuses_a_missing_part);
    RUN_TEST(test_a_line_in_pieces_is_answered_with_a_line);
    RUN_TEST(test_the_next_line_waits_until_the_answer_is_sent);
    RUN_TEST(test_an_unsealed_line_holds_at_most_512_bytes);
    RUN_TEST(test_a_line_longer_than_any_is_garbled_and_the_next_is_not);
    RUN_TEST(test_a_sealed_line_is_answered_with_a_sealed_line);
    RUN_TEST(test_the_longest_sealed_line_is_answered);
    RUN_TEST(test_a_pass_inside_a_session_is_answered_sealed);
    RUN_TEST(test_a_line_that_does_not_open_drops_the_connection);
    RUN_TEST(test_a_sealed_line_that_is_too_long_drops_the_connection);
    RUN_TEST(test_a_session_that_can_seal_no_more_drops_the_connection);
    RUN_TEST(test_a_new_connection_starts_unsealed_and_forgets_half_a_line);
    RUN_TEST(test_a_drop_while_working_answers_nobody);
    RUN_TEST(test_work_that_finishes_while_dropping_answers_nobody);
    RUN_TEST(test_done_ends_the_run_once_its_answer_is_sent);
    RUN_TEST(test_an_ending_run_waits_for_neither_the_answer_nor_the_drop_for_long);
    RUN_TEST(test_a_message_while_ending_is_refused);
    RUN_TEST(test_a_run_ends_after_a_minute_with_nobody_connected);
    RUN_TEST(test_a_quiet_phone_holds_a_run_for_three_minutes);
    RUN_TEST(test_a_longer_idle_time_holds_for_a_connected_phone_too);
    RUN_TEST(test_messages_keep_a_run_open_but_never_past_ten_minutes);
    RUN_TEST(test_a_locked_connection_is_dropped_after_half_a_minute);
    RUN_TEST(test_a_stopped_run_ends);
    RUN_TEST(test_a_phone_that_connects_outside_a_run_is_dropped);
    RUN_TEST(test_a_phone_still_there_when_a_run_begins_is_dropped);
    RUN_TEST(test_a_request_is_wiped_once_it_is_read);
    RUN_TEST(test_no_data_feeds_nothing);
    return UNITY_END();
}
