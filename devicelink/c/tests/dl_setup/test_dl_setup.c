#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "conformance.h"
#include "corely/base64.h"
#include "corely/dl_setup.h"
#include "corely/json.h"
#include "corely/status.h"
#include "unity.h"

#define LINE_MAX_BYTES 1100U
#define GARBLED "{`op`:null,`ok`:false,`error`:`not a JSON object`}"
#define BAD_SHARE                                                                                  \
    "{`op`:`hello`,`ok`:false,`id`:1,`error`:`share must be 32 bytes in Base64`,"                  \
    "`code`:`bad_message`}"
#define NO_PASS(error) "{`op`:`nearby`,`ok`:false,`error`:`" error "`}"

static corely_json_token_t tokens[DL_SETUP_TOKENS];
static char kept[DL_SETUP_ANSWER_MAX];
static char loose[DL_SETUP_ANSWER_MAX];
static dl_identity_t identity;
static dl_setup_config_t config;
static dl_setup_t setup;

static uint8_t challenge_bytes[16];
static uint8_t secret[32];
static bool no_random;
static bool knows_owner;
static bool paired;
static const char *settings_id;
static unsigned changes;
static unsigned finishes;
static unsigned runs;
static bool was_cancelled;

static const char *quoted(const char *text)
{
    static char lines[2][LINE_MAX_BYTES];
    static size_t turn;
    size_t length = strlen(text);

    turn = 1U - turn;
    TEST_ASSERT_LESS_THAN_size_t(LINE_MAX_BYTES, length);
    for (size_t i = 0U; i <= length; i++)
    {
        lines[turn][i] = (text[i] == '`') ? '"' : text[i];
    }
    return lines[turn];
}

static corely_status_t give_random(void *context, uint8_t *out, size_t length)
{
    (void)context;
    if (no_random)
    {
        return CORELY_E_IO;
    }
    memcpy(out, (length == sizeof(secret)) ? secret : challenge_bytes, length);
    return CORELY_OK;
}

static corely_status_t add(corely_json_writer_t *writer, const char *key, const char *value)
{
    corely_status_t status = corely_json_key(writer, key, strlen(key));

    if (status != CORELY_OK)
    {
        return status;
    }
    return (value == NULL) ? corely_json_null(writer)
                           : corely_json_string(writer, value, strlen(value));
}

static corely_status_t say_hello(void *context, corely_json_writer_t *writer)
{
    (void)context;
    TEST_ASSERT_EQUAL(CORELY_OK, add(writer, "mac", CASE_SETUP_0_ANSWER_MAC));
    TEST_ASSERT_EQUAL(CORELY_OK, add(writer, "public_key", identity.public_key));
    TEST_ASSERT_EQUAL(CORELY_OK, add(writer, "algorithm", DL_IDENTITY_ALGORITHM));
    TEST_ASSERT_EQUAL(CORELY_OK, add(writer, "fw", CASE_SETUP_0_ANSWER_FW));
    TEST_ASSERT_EQUAL(CORELY_OK, add(writer, "board", CASE_SETUP_0_ANSWER_BOARD));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_json_key(writer, "paired", 6U));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_json_bool(writer, paired));
    return add(writer, "settings_id", settings_id);
}

static corely_status_t fail_hello(void *context, corely_json_writer_t *writer)
{
    (void)context;
    (void)writer;
    return CORELY_E_TOO_LARGE;
}

static void know_owner(void *context, dl_nearby_known_t *known)
{
    (void)context;
    if (knows_owner)
    {
        known->key = dl_text_of(CASE_NEARBY_PASS_PUBLIC_KEY);
        known->has_now = true;
        known->now = CASE_NEARBY_PASS_NOW;
    }
}

static void count_change(void *context)
{
    (void)context;
    changes++;
}

static void count_finish(void *context, bool cancelled)
{
    (void)context;
    finishes++;
    was_cancelled = cancelled;
}

static const char *run_lamp(void *context, const corely_json_doc_t *message,
                            corely_json_writer_t *answer)
{
    size_t value = 0U;

    (void)context;
    runs++;
    if (corely_json_find(message, 0U, "on", 2U, &value) != CORELY_OK)
    {
        return "on is missing";
    }
    TEST_ASSERT_EQUAL(CORELY_OK, corely_json_key(answer, "lit", 3U));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_json_int(answer, (int64_t)runs));
    return NULL;
}

static const char *run_flood(void *context, const corely_json_doc_t *message,
                             corely_json_writer_t *answer)
{
    static char flood[DL_SETUP_ANSWER_MAX];

    (void)context;
    (void)message;
    memset(flood, 'f', sizeof(flood));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_json_key(answer, "flood", 5U));
    TEST_ASSERT_EQUAL(CORELY_E_TOO_LARGE, corely_json_string(answer, flood, sizeof(flood)));
    return NULL;
}

static const dl_setup_op_t ops[] = {{"lamp", run_lamp}, {"flood", run_flood}, {"status", run_lamp}};
static const char *const hosts[] = {CASE_DEVICE_URL_ALLOWED_HOSTS_0,
                                    CASE_DEVICE_URL_ALLOWED_HOSTS_1};
static const char *const button_only[] = {"wifi", "device_url", "lamp"};

static void decode(uint8_t *out, size_t length, const char *text)
{
    size_t written = 0U;

    TEST_ASSERT_EQUAL(CORELY_OK, corely_base64_decode(out, length, text, strlen(text), &written));
    TEST_ASSERT_EQUAL_size_t(length, written);
}

static void make(const char *seed_text, const char *mac)
{
    uint8_t seed[CORELY_SIGN_SEED_BYTES];
    const dl_setup_config_t made = {
        .hooks = {.random = give_random,
                  .hello = say_hello,
                  .owner = know_owner,
                  .changed = count_change,
                  .finished = count_finish},
        .identity = &identity,
        .mac = mac,
        .hosts = hosts,
        .host_count = 2U,
        .button_only = button_only,
        .button_only_count = 3U,
        .ops = ops,
        .op_count = 3U,
        .tokens = tokens,
        .kept = kept,
        .loose = loose,
    };

    decode(seed, sizeof(seed), seed_text);
    TEST_ASSERT_EQUAL(CORELY_OK, dl_identity_init(&identity, seed));
    config = made;
    TEST_ASSERT_EQUAL(CORELY_OK, dl_setup_init(&setup, &config));
}

static unsigned nibble(char symbol)
{
    return (unsigned)((symbol <= '9') ? (symbol - '0') : ((symbol - 'a') + 10));
}

static void use_challenge(const char *hex)
{
    for (size_t i = 0U; i < sizeof(challenge_bytes); i++)
    {
        challenge_bytes[i] = (uint8_t)((nibble(hex[2U * i]) * 16U) + nibble(hex[(2U * i) + 1U]));
    }
}

void setUp(void)
{
    no_random = false;
    knows_owner = true;
    paired = false;
    settings_id = NULL;
    changes = 0U;
    finishes = 0U;
    runs = 0U;
    was_cancelled = false;
    make(CASE_SEALED_DEVICE_SEED, CASE_NEARBY_PASS_MAC);
    decode(secret, sizeof(secret), CASE_SEALED_DEVICE_SECRET);
    use_challenge(CASE_NEARBY_PASS_CHALLENGE);
    dl_setup_begin(&setup, false);
}

void tearDown(void)
{
}

static dl_setup_step_t handle(const char *request)
{
    return dl_setup_handle(&setup, quoted(request), strlen(request));
}

static void assert_text(const char *expected)
{
    static char shown[DL_SETUP_ANSWER_MAX + 1U];

    memcpy(shown, setup.answer.data, setup.answer.length);
    shown[setup.answer.length] = '\0';
    TEST_ASSERT_EQUAL_STRING(quoted(expected), shown);
}

static void assert_answer(const char *expected, const char *request)
{
    dl_setup_step_t step = handle(request);

    if (step == DL_SETUP_WORKING)
    {
        dl_setup_work(&setup);
        step = dl_setup_finish(&setup);
    }
    TEST_ASSERT_EQUAL(DL_SETUP_ANSWERED, step);
    assert_text(expected);
}

static bool answer_holds(const char *part)
{
    const char *wanted = quoted(part);
    size_t length = strlen(wanted);

    for (size_t i = 0U; (i + length) <= setup.answer.length; i++)
    {
        if (memcmp(&setup.answer.data[i], wanted, length) == 0)
        {
            return true;
        }
    }
    return false;
}

static const char *join(const char *const *parts, size_t count)
{
    static char joined[LINE_MAX_BYTES];
    size_t at = 0U;

    for (size_t i = 0U; i < count; i++)
    {
        size_t length = strlen(parts[i]);
        TEST_ASSERT_LESS_THAN_size_t(sizeof(joined), at + length);
        memcpy(&joined[at], parts[i], length);
        at += length;
    }
    joined[at] = '\0';
    return joined;
}

static const char *pass_for(const char *mac, const char *signature)
{
    const char *const parts[] = {"{`op`:`nearby`,`pass`:{`mac`:`", mac,
                                 "`,`challenge`:`" CASE_NEARBY_PASS_CHALLENGE
                                 "`,`expires`:1765000300,`signature`:`",
                                 signature, "`}}"};

    return join(parts, sizeof(parts) / sizeof(parts[0]));
}

static const char *good_pass(void)
{
    return pass_for(CASE_NEARBY_PASS_MAC, CASE_NEARBY_PASS_SIGNATURE);
}

static void begin_locked(void)
{
    dl_setup_begin(&setup, true);
    TEST_ASSERT_EQUAL(DL_SETUP_ANSWERED, handle("{`op`:`hello`}"));
}

static void unlock(void)
{
    begin_locked();
    assert_answer("{`op`:`nearby`,`ok`:true}", good_pass());
}

static void test_every_frozen_message_the_link_owns_is_answered_as_recorded(void)
{
    make(CASE_SIGNED_REQUESTS_0_SEED, CASE_SETUP_0_ANSWER_MAC);
    assert_answer(CASE_SETUP_0_ANSWER_JSON, CASE_SETUP_0_REQUEST_JSON);
    assert_answer(CASE_SETUP_2_ANSWER_JSON, CASE_SETUP_2_REQUEST_JSON);
    assert_answer(CASE_SETUP_3_ANSWER_JSON, CASE_SETUP_3_REQUEST_JSON);
    assert_answer(CASE_SETUP_7_ANSWER_JSON, CASE_SETUP_7_REQUEST_JSON);
    assert_answer(CASE_SETUP_8_ANSWER_JSON, CASE_SETUP_8_REQUEST_JSON);
}

static void test_bad_wifi_is_refused_in_the_recorded_shape(void)
{
    assert_answer(CASE_REFUSED_JSON, "{`op`:`wifi`,`ssid`:``,`password`:`x`}");
    assert_answer(CASE_REFUSED_JSON, "{`op`:`wifi`,`password`:`x`}");
    assert_answer(CASE_REFUSED_JSON, "{`op`:`wifi`,`ssid`:7,`password`:`x`}");
    assert_answer(CASE_REFUSED_JSON,
                  "{`op`:`wifi`,`ssid`:`123456789012345678901234567890123`,`password`:`x`}");
    assert_answer("{`op`:`wifi`,`ok`:false,`error`:`password must be up to 63 characters`}",
                  "{`op`:`wifi`,`ssid`:`home`}");
    TEST_ASSERT_FALSE(setup.staged.has_wifi);
    TEST_ASSERT_EQUAL_UINT(0U, changes);
}

static void test_wifi_is_staged_whole_and_discard_wipes_it(void)
{
    static const uint8_t nothing[DL_SETUP_PASSWORD_MAX] = {0U};

    assert_answer(CASE_SETUP_2_ANSWER_JSON, CASE_SETUP_2_REQUEST_JSON);
    TEST_ASSERT_TRUE(setup.staged.has_wifi);
    TEST_ASSERT_EQUAL_size_t(4U, setup.staged.ssid_length);
    TEST_ASSERT_EQUAL_MEMORY("home", setup.staged.ssid, 4U);
    TEST_ASSERT_EQUAL_size_t(6U, setup.staged.password_length);
    TEST_ASSERT_EQUAL_MEMORY("secret", setup.staged.password, 6U);
    TEST_ASSERT_EQUAL_UINT(1U, changes);
    assert_answer("{`op`:`wifi`,`ok`:true}", "{`op`:`wifi`,`ssid`:`open`,`password`:``}");
    TEST_ASSERT_EQUAL_size_t(0U, setup.staged.password_length);
    dl_setup_discard(&setup);
    TEST_ASSERT_FALSE(setup.staged.has_wifi);
    TEST_ASSERT_EQUAL_MEMORY(nothing, setup.staged.password, sizeof(nothing));
}

static void test_a_request_with_an_id_gets_it_back_with_the_link_version(void)
{
    TEST_ASSERT_EQUAL_INT(CASE_REQUEST_IDS_LINK, DL_SETUP_LINK);
    TEST_ASSERT_EQUAL(DL_SETUP_ANSWERED, handle(CASE_REQUEST_IDS_HELLO_REQUEST_JSON));
    TEST_ASSERT_TRUE(answer_holds("{`op`:`hello`,`ok`:true,`id`:1,"));
    TEST_ASSERT_TRUE(answer_holds("`link`:2}"));
}

static void test_a_refusal_with_an_id_carries_its_code(void)
{
    assert_answer(CASE_REQUEST_IDS_REFUSED_ANSWER_JSON, CASE_REQUEST_IDS_REFUSED_REQUEST_JSON);
    assert_answer(CASE_REQUEST_IDS_UNKNOWN_OP_ANSWER_JSON,
                  CASE_REQUEST_IDS_UNKNOWN_OP_REQUEST_JSON);
    dl_setup_begin(&setup, true);
    assert_answer(CASE_REQUEST_IDS_LOCKED_ANSWER_JSON, CASE_REQUEST_IDS_LOCKED_REQUEST_JSON);
}

static void test_a_repeat_gets_the_same_answer_without_running_again(void)
{
    const char *first = "{`op`:`lamp`,`id`:5,`on`:1}";
    const char *answer = "{`op`:`lamp`,`ok`:true,`id`:5,`lit`:1}";

    assert_answer(answer, first);
    assert_answer(answer, first);
    TEST_ASSERT_EQUAL_UINT(1U, runs);
    assert_answer("{`op`:`lamp`,`ok`:true,`lit`:2}", "{`op`:`lamp`,`on`:1}");
    assert_answer(GARBLED, "garbled");
    assert_answer(answer, first);
    assert_answer("{`op`:`done`,`ok`:true,`id`:5}", "{`op`:`done`,`id`:5}");
    assert_answer("{`op`:`lamp`,`ok`:true,`id`:5,`lit`:3}", first);
}

static void test_a_new_connection_forgets_the_last_request(void)
{
    assert_answer("{`op`:`lamp`,`ok`:true,`id`:5,`lit`:1}", "{`op`:`lamp`,`id`:5,`on`:1}");
    dl_setup_disconnected(&setup);
    assert_answer("{`op`:`lamp`,`ok`:true,`id`:5,`lit`:2}", "{`op`:`lamp`,`id`:5,`on`:1}");
}

static void test_only_whole_numbers_are_ids(void)
{
    assert_answer("{`op`:`done`,`ok`:true}", "{`op`:`done`,`id`:`1`}");
    assert_answer("{`op`:`done`,`ok`:true}", "{`op`:`done`,`id`:true}");
    assert_answer("{`op`:`done`,`ok`:true}", "{`op`:`done`,`id`:1.5}");
    assert_answer("{`op`:`done`,`ok`:true}", "{`op`:`done`,`id`:null}");
    assert_answer("{`op`:`done`,`ok`:true,`id`:0}", "{`op`:`done`,`id`:0}");
}

static void test_anything_that_is_not_an_object_is_garbled(void)
{
    assert_answer(GARBLED, "");
    assert_answer(GARBLED, "[]");
    assert_answer(GARBLED, "7");
    assert_answer(GARBLED, "`hello`");
    assert_answer(GARBLED, "{`op`:`done`");
    assert_answer(GARBLED, "{}{}");
}

static void test_an_op_that_is_not_one_is_unknown(void)
{
    const char *nameless = "{`op`:null,`ok`:false,`error`:`unknown op`}";

    assert_answer(nameless, "{}");
    assert_answer(nameless, "{`op`:3}");
    assert_answer(nameless, "{`op`:`123456789012345678901234567890123`}");
    assert_answer("{`op`:`fly`,`ok`:false,`error`:`unknown op`}", "{`op`:`fly`}");
}

static void test_a_product_op_answers_refuses_and_cannot_overflow(void)
{
    assert_answer("{`op`:`lamp`,`ok`:false,`id`:1,`error`:`on is missing`,`code`:`refused`}",
                  "{`op`:`lamp`,`id`:1}");
    assert_answer("{`op`:`flood`,`ok`:false,`error`:`the answer is too long`}", "{`op`:`flood`}");
}

static dl_setup_step_t send_url(const char *url)
{
    char request[LINE_MAX_BYTES];
    size_t written = 0U;
    corely_json_writer_t writer;

    corely_json_writer_init(&writer, request, sizeof(request));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_json_begin_object(&writer));
    TEST_ASSERT_EQUAL(CORELY_OK, add(&writer, "op", "device_url"));
    TEST_ASSERT_EQUAL(CORELY_OK, add(&writer, "url", url));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_json_end_object(&writer));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_json_writer_finish(&writer, &written));
    return dl_setup_handle(&setup, request, written);
}

static void assert_url_refused(const char *url, const char *error)
{
    char expected[LINE_MAX_BYTES];
    size_t written = 0U;
    corely_json_writer_t writer;

    corely_json_writer_init(&writer, expected, sizeof(expected));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_json_begin_object(&writer));
    TEST_ASSERT_EQUAL(CORELY_OK, add(&writer, "op", "device_url"));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_json_key(&writer, "ok", 2U));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_json_bool(&writer, false));
    TEST_ASSERT_EQUAL(CORELY_OK, add(&writer, "error", error));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_json_end_object(&writer));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_json_writer_finish(&writer, &written));
    expected[written] = '\0';
    TEST_ASSERT_EQUAL(DL_SETUP_ANSWERED, send_url(url));
    assert_text(expected);
    TEST_ASSERT_FALSE(setup.staged.has_url);
}

#define URL_REFUSED(i)                                                                             \
    assert_url_refused(CASE_DEVICE_URL_REFUSED_##i##_URL, CASE_DEVICE_URL_REFUSED_##i##_ERROR);

static void test_every_conformance_url_refused_has_its_error(void)
{
    CASE_DEVICE_URL_REFUSED_EACH(URL_REFUSED)
    setup.config.host_count = 0U;
    assert_url_refused("https://api.example/x/", CASE_DEVICE_URL_NONE_ALLOWED_ERROR);
}

static void test_a_url_that_is_not_plain_text_is_refused(void)
{
    static char longest[DL_SETUP_URL_MAX + 1U];

    assert_url_refused("https://api.example/a b", "url must hold only plain characters");
    assert_url_refused("https://api.example/a\r\nb", "url must hold only plain characters");
    memset(longest, 'a', sizeof(longest) - 1U);
    memcpy(longest, "https://api.example/", 20U);
    assert_url_refused(longest, "url is too long");
    assert_answer("{`op`:`device_url`,`ok`:false,`error`:`url must start with https://`}",
                  "{`op`:`device_url`}");
    assert_answer("{`op`:`device_url`,`ok`:false,`error`:`url must start with https://`}",
                  "{`op`:`device_url`,`url`:7}");
}

static void test_a_long_refused_host_is_cut_short(void)
{
    char url[DL_SETUP_URL_MAX];

    memset(url, 'h', sizeof(url));
    memcpy(url, "https://", 8U);
    url[sizeof(url) - 1U] = '\0';
    TEST_ASSERT_EQUAL(DL_SETUP_ANSWERED, send_url(url));
    TEST_ASSERT_EQUAL_size_t(DL_SETUP_ERROR_MAX, strlen(setup.error));
    TEST_ASSERT_TRUE(answer_holds("url must be on api.example, localhost:8443, not hhh"));
}

static void assert_url_staged(const char *expected, const char *url)
{
    TEST_ASSERT_EQUAL(DL_SETUP_ANSWERED, send_url(url));
    assert_text("{`op`:`device_url`,`ok`:true}");
    TEST_ASSERT_TRUE(setup.staged.has_url);
    TEST_ASSERT_EQUAL_size_t(strlen(expected), setup.staged.url_length);
    TEST_ASSERT_EQUAL_MEMORY(expected, setup.staged.url, setup.staged.url_length);
}

#define URL_ALLOWED(i)                                                                             \
    assert_url_staged(CASE_DEVICE_URL_ALLOWED_##i##_1, CASE_DEVICE_URL_ALLOWED_##i##_0);

static void test_every_conformance_url_allowed_is_staged(void)
{
    CASE_DEVICE_URL_ALLOWED_EACH(URL_ALLOWED)
}

static void test_the_longest_url_is_staged_with_its_slash(void)
{
    static char longest[DL_SETUP_URL_MAX];
    static char expected[DL_SETUP_URL_MAX + 1U];

    memset(longest, 'a', sizeof(longest) - 1U);
    memcpy(longest, "https://api.example/", 20U);
    memcpy(expected, longest, sizeof(longest) - 1U);
    expected[sizeof(longest) - 1U] = '/';
    assert_url_staged(expected, longest);
}

static void test_done_and_cancel_finish_and_cancel_discards(void)
{
    assert_answer("{`op`:`wifi`,`ok`:true}", CASE_SETUP_2_REQUEST_JSON);
    assert_answer("{`op`:`done`,`ok`:true}", "{`op`:`done`}");
    TEST_ASSERT_EQUAL_UINT(1U, finishes);
    TEST_ASSERT_FALSE(was_cancelled);
    TEST_ASSERT_TRUE(setup.staged.has_wifi);
    assert_answer("{`op`:`cancel`,`ok`:true}", "{`op`:`cancel`}");
    TEST_ASSERT_EQUAL_UINT(2U, finishes);
    TEST_ASSERT_TRUE(was_cancelled);
    TEST_ASSERT_FALSE(setup.staged.has_wifi);
}

static void test_nobody_listening_is_fine(void)
{
    setup.config.hooks.changed = NULL;
    setup.config.hooks.finished = NULL;
    assert_answer("{`op`:`wifi`,`ok`:true}", CASE_SETUP_2_REQUEST_JSON);
    assert_answer("{`op`:`done`,`ok`:true}", "{`op`:`done`}");
}

static void test_settings_id_and_paired_are_answered_in_hello(void)
{
    paired = true;
    settings_id = "abc";
    TEST_ASSERT_EQUAL(DL_SETUP_ANSWERED, handle("{`op`:`hello`}"));
    TEST_ASSERT_TRUE(answer_holds("`paired`:true,`settings_id`:`abc`}"));
    TEST_ASSERT_FALSE(answer_holds("challenge"));
}

static void test_locked_allows_only_the_listed_ops(void)
{
    begin_locked();
    TEST_ASSERT_TRUE(answer_holds("`challenge`:`" CASE_NEARBY_PASS_CHALLENGE "`}"));
    assert_answer("{`op`:`wifi`,`ok`:false,`error`:`" CASE_NEARBY_PASS_LOCKED_ERROR "`}",
                  CASE_SETUP_2_REQUEST_JSON);
    assert_answer("{`op`:`device_url`,`ok`:false,`error`:`" CASE_NEARBY_PASS_LOCKED_ERROR "`}",
                  CASE_SETUP_3_REQUEST_JSON);
    assert_answer("{`op`:`lamp`,`ok`:false,`error`:`" CASE_NEARBY_PASS_LOCKED_ERROR "`}",
                  "{`op`:`lamp`,`on`:1}");
    TEST_ASSERT_EQUAL_UINT(0U, runs);
    assert_answer("{`op`:`done`,`ok`:true}", "{`op`:`done`}");
    assert_answer("{`op`:`cancel`,`ok`:true}", "{`op`:`cancel`}");
}

static void test_a_good_pass_unlocks_all_but_what_is_kept_for_the_button(void)
{
    unlock();
    TEST_ASSERT_FALSE(setup.locked);
    assert_answer("{`op`:`lamp`,`ok`:false,`id`:9,`error`:`" CASE_NEARBY_PASS_KEPT_FROM_PASS_ERROR
                  "`,`code`:`button_only`}",
                  "{`op`:`lamp`,`id`:9,`on`:1}");
    assert_answer("{`op`:`status`,`ok`:true,`lit`:1}", "{`op`:`status`,`on`:1}");
}

static void test_a_button_session_is_free_of_what_a_pass_keeps(void)
{
    assert_answer("{`op`:`lamp`,`ok`:true,`lit`:1}", "{`op`:`lamp`,`on`:1}");
}

static void test_a_pass_works_once(void)
{
    unlock();
    assert_answer(NO_PASS(CASE_NEARBY_PASS_REFUSED_1_ERROR), good_pass());
}

static void test_a_pass_before_hello_is_refused(void)
{
    dl_setup_begin(&setup, true);
    assert_answer(NO_PASS(CASE_NEARBY_PASS_REFUSED_1_ERROR), good_pass());
}

static void test_a_bad_pass_says_why_and_stays_locked(void)
{
    begin_locked();
    assert_answer(NO_PASS(CASE_NEARBY_PASS_REFUSED_0_ERROR), pass_for("28cdc1a70000", "x"));
    assert_answer(NO_PASS(CASE_NEARBY_PASS_REFUSED_0_ERROR), pass_for("28cdc1a700a7ff", "x"));
    assert_answer(NO_PASS(CASE_NEARBY_PASS_REFUSED_4_ERROR), pass_for(CASE_NEARBY_PASS_MAC, "x"));
    assert_answer(NO_PASS("expires must be a whole number of seconds"),
                  "{`op`:`nearby`,`pass`:{`expires`:1.5}}");
    assert_answer(NO_PASS("pass must be an object"), "{`op`:`nearby`,`pass`:`x`}");
    assert_answer(NO_PASS("pass must be an object"), "{`op`:`nearby`}");
    knows_owner = false;
    assert_answer(NO_PASS(CASE_NEARBY_PASS_REFUSED_5_ERROR), good_pass());
    TEST_ASSERT_TRUE(setup.locked);
}

static void test_a_drop_locks_a_locked_run_again_and_drops_what_it_held(void)
{
    unlock();
    setup.staged.has_wifi = true;
    dl_setup_disconnected(&setup);
    TEST_ASSERT_TRUE(setup.locked);
    TEST_ASSERT_FALSE(setup.passed);
    TEST_ASSERT_FALSE(setup.has_challenge);
    TEST_ASSERT_FALSE(setup.staged.has_wifi);
}

static void test_a_drop_leaves_a_button_run_alone(void)
{
    assert_answer("{`op`:`wifi`,`ok`:true}", CASE_SETUP_2_REQUEST_JSON);
    dl_setup_disconnected(&setup);
    TEST_ASSERT_FALSE(setup.locked);
    TEST_ASSERT_TRUE(setup.staged.has_wifi);
}

static void test_while_ending_everything_is_refused_until_the_next_run(void)
{
    dl_setup_end(&setup);
    assert_answer("{`op`:`done`,`ok`:false,`id`:1,`error`:`" CASE_NEARBY_PASS_ENDING_ERROR
                  "`,`code`:`ending`}",
                  "{`op`:`done`,`id`:1}");
    assert_answer("{`op`:`fly`,`ok`:false,`error`:`" CASE_NEARBY_PASS_ENDING_ERROR "`}",
                  "{`op`:`fly`}");
    dl_setup_begin(&setup, false);
    assert_answer("{`op`:`done`,`ok`:true}", "{`op`:`done`}");
}

static void start_session(void)
{
    use_challenge(CASE_SEALED_HELLO_ANSWER_HAS_CHALLENGE);
    TEST_ASSERT_EQUAL(DL_SETUP_WORKING, handle(CASE_SEALED_HELLO_REQUEST_JSON));
    TEST_ASSERT_EQUAL(DL_SETUP_NOTHING, handle("{`op`:`done`}"));
    dl_setup_work(&setup);
    TEST_ASSERT_EQUAL(DL_SETUP_ANSWERED, dl_setup_finish(&setup));
    TEST_ASSERT_TRUE(setup.session.active);
}

static void test_a_share_starts_a_sealed_session_as_recorded(void)
{
    start_session();
    TEST_ASSERT_TRUE(answer_holds("{`op`:`hello`,`ok`:true,`id`:1,`mac`:"));
    TEST_ASSERT_TRUE(answer_holds("`link`:3,`max_request`:512,`max_reply`:1024,"
                                  "`challenge`:`" CASE_SEALED_HELLO_ANSWER_HAS_CHALLENGE
                                  "`,`share`:`" CASE_SEALED_HELLO_ANSWER_HAS_SHARE
                                  "`,`session`:`" CASE_SEALED_HELLO_ANSWER_HAS_SESSION "`}"));
    TEST_ASSERT_EQUAL(DL_SETUP_NOTHING, dl_setup_finish(&setup));
}

static void test_a_hello_inside_a_session_opens_no_new_one(void)
{
    uint8_t key[32];

    start_session();
    memcpy(key, setup.session.receive_key, sizeof(key));
    TEST_ASSERT_EQUAL(DL_SETUP_ANSWERED, handle("{`op`:`hello`,`id`:2,`share`:"
                                                "`" CASE_SEALED_HELLO_REQUEST_SHARE "`}"));
    TEST_ASSERT_TRUE(answer_holds("`link`:2}"));
    TEST_ASSERT_EQUAL_MEMORY(key, setup.session.receive_key, sizeof(key));
}

static void test_a_session_ends_with_its_connection(void)
{
    start_session();
    dl_setup_disconnected(&setup);
    TEST_ASSERT_FALSE(setup.session.active);
}

static void test_every_conformance_refused_hello_is_answered_as_recorded(void)
{
    assert_answer(CASE_SEALED_REFUSED_HELLO_0_ANSWER_JSON,
                  CASE_SEALED_REFUSED_HELLO_0_REQUEST_JSON);
    assert_answer(CASE_SEALED_REFUSED_HELLO_2_ANSWER_JSON,
                  CASE_SEALED_REFUSED_HELLO_2_REQUEST_JSON);
    dl_setup_disconnected(&setup);
    assert_answer(CASE_SEALED_REFUSED_HELLO_1_ANSWER_JSON,
                  CASE_SEALED_REFUSED_HELLO_1_REQUEST_JSON);
    dl_setup_disconnected(&setup);
    assert_answer(BAD_SHARE, "{`op`:`hello`,`id`:1,`share`:7}");
    dl_setup_disconnected(&setup);
    assert_answer(BAD_SHARE,
                  "{`op`:`hello`,`id`:1,`share`:`!aYx7t4b+cmPEgMs3q3Q56B5OY/HhriMyEbsia+FpRo=`}");
    TEST_ASSERT_FALSE(setup.session.active);
}

static void test_no_random_numbers_means_no_hello_that_needs_them(void)
{
    no_random = true;
    assert_answer("{`op`:`hello`,`ok`:false,`id`:1,"
                  "`error`:`this device has no random numbers yet`,`code`:`refused`}",
                  CASE_SEALED_HELLO_REQUEST_JSON);
    dl_setup_begin(&setup, true);
    assert_answer("{`op`:`hello`,`ok`:false,`error`:`this device has no random numbers yet`}",
                  "{`op`:`hello`}");
    TEST_ASSERT_FALSE(setup.has_challenge);
}

static void test_a_drop_while_working_answers_nothing_and_leaves_no_session(void)
{
    static const uint8_t nothing[32] = {0U};

    TEST_ASSERT_EQUAL(DL_SETUP_WORKING, handle(CASE_SEALED_HELLO_REQUEST_JSON));
    dl_setup_disconnected(&setup);
    TEST_ASSERT_EQUAL(DL_SETUP_NOTHING, handle("{`op`:`done`}"));
    dl_setup_work(&setup);
    TEST_ASSERT_EQUAL(DL_SETUP_NOTHING, dl_setup_finish(&setup));
    TEST_ASSERT_FALSE(setup.session.active);
    TEST_ASSERT_EQUAL_MEMORY(nothing, setup.session.send_key, sizeof(nothing));
    assert_answer("{`op`:`done`,`ok`:true}", "{`op`:`done`}");
}

static void test_a_pass_that_checks_out_after_the_phone_left_unlocks_nothing(void)
{
    begin_locked();
    TEST_ASSERT_EQUAL(DL_SETUP_WORKING, handle(good_pass()));
    dl_setup_disconnected(&setup);
    dl_setup_work(&setup);
    TEST_ASSERT_EQUAL(DL_SETUP_NOTHING, dl_setup_finish(&setup));
    TEST_ASSERT_TRUE(setup.locked);
    TEST_ASSERT_FALSE(setup.passed);
}

static void test_work_that_finishes_while_ending_is_refused(void)
{
    begin_locked();
    TEST_ASSERT_EQUAL(DL_SETUP_WORKING, handle(good_pass()));
    dl_setup_work(&setup);
    dl_setup_end(&setup);
    TEST_ASSERT_EQUAL(DL_SETUP_ANSWERED, dl_setup_finish(&setup));
    assert_text(NO_PASS(CASE_NEARBY_PASS_ENDING_ERROR));
    TEST_ASSERT_TRUE(setup.locked);
}

static void test_a_hello_that_does_not_fit_leaves_no_session(void)
{
    setup.config.hooks.hello = fail_hello;
    assert_answer("{`op`:`hello`,`ok`:false,`id`:1,`error`:`the answer is too long`,"
                  "`code`:`refused`}",
                  CASE_SEALED_HELLO_REQUEST_JSON);
    TEST_ASSERT_FALSE(setup.session.active);
}

static void assert_init_refused(void)
{
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, dl_setup_init(&setup, &config));
    make(CASE_SEALED_DEVICE_SEED, CASE_NEARBY_PASS_MAC);
}

static void test_init_refuses_a_missing_part(void)
{
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, dl_setup_init(NULL, &config));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, dl_setup_init(&setup, NULL));
    config.hooks.random = NULL;
    assert_init_refused();
    config.hooks.hello = NULL;
    assert_init_refused();
    config.hooks.owner = NULL;
    assert_init_refused();
    config.identity = NULL;
    assert_init_refused();
    config.mac = NULL;
    assert_init_refused();
    config.tokens = NULL;
    assert_init_refused();
    config.kept = NULL;
    assert_init_refused();
    config.loose = NULL;
    assert_init_refused();
    config.hosts = NULL;
    assert_init_refused();
    config.ops = NULL;
    assert_init_refused();
    config.button_only = NULL;
    assert_init_refused();
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_every_frozen_message_the_link_owns_is_answered_as_recorded);
    RUN_TEST(test_bad_wifi_is_refused_in_the_recorded_shape);
    RUN_TEST(test_wifi_is_staged_whole_and_discard_wipes_it);
    RUN_TEST(test_a_request_with_an_id_gets_it_back_with_the_link_version);
    RUN_TEST(test_a_refusal_with_an_id_carries_its_code);
    RUN_TEST(test_a_repeat_gets_the_same_answer_without_running_again);
    RUN_TEST(test_a_new_connection_forgets_the_last_request);
    RUN_TEST(test_only_whole_numbers_are_ids);
    RUN_TEST(test_anything_that_is_not_an_object_is_garbled);
    RUN_TEST(test_an_op_that_is_not_one_is_unknown);
    RUN_TEST(test_a_product_op_answers_refuses_and_cannot_overflow);
    RUN_TEST(test_every_conformance_url_refused_has_its_error);
    RUN_TEST(test_a_url_that_is_not_plain_text_is_refused);
    RUN_TEST(test_a_long_refused_host_is_cut_short);
    RUN_TEST(test_every_conformance_url_allowed_is_staged);
    RUN_TEST(test_the_longest_url_is_staged_with_its_slash);
    RUN_TEST(test_done_and_cancel_finish_and_cancel_discards);
    RUN_TEST(test_nobody_listening_is_fine);
    RUN_TEST(test_settings_id_and_paired_are_answered_in_hello);
    RUN_TEST(test_locked_allows_only_the_listed_ops);
    RUN_TEST(test_a_good_pass_unlocks_all_but_what_is_kept_for_the_button);
    RUN_TEST(test_a_button_session_is_free_of_what_a_pass_keeps);
    RUN_TEST(test_a_pass_works_once);
    RUN_TEST(test_a_pass_before_hello_is_refused);
    RUN_TEST(test_a_bad_pass_says_why_and_stays_locked);
    RUN_TEST(test_a_drop_locks_a_locked_run_again_and_drops_what_it_held);
    RUN_TEST(test_a_drop_leaves_a_button_run_alone);
    RUN_TEST(test_while_ending_everything_is_refused_until_the_next_run);
    RUN_TEST(test_a_share_starts_a_sealed_session_as_recorded);
    RUN_TEST(test_a_hello_inside_a_session_opens_no_new_one);
    RUN_TEST(test_a_session_ends_with_its_connection);
    RUN_TEST(test_every_conformance_refused_hello_is_answered_as_recorded);
    RUN_TEST(test_no_random_numbers_means_no_hello_that_needs_them);
    RUN_TEST(test_a_drop_while_working_answers_nothing_and_leaves_no_session);
    RUN_TEST(test_a_pass_that_checks_out_after_the_phone_left_unlocks_nothing);
    RUN_TEST(test_work_that_finishes_while_ending_is_refused);
    RUN_TEST(test_a_hello_that_does_not_fit_leaves_no_session);
    RUN_TEST(test_init_refuses_a_missing_part);
    return UNITY_END();
}
