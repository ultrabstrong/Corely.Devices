#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "corely/host/https.h"
#include "corely/host/ota.h"
#include "corely/host/power.h"
#include "corely/host/sntp.h"
#include "corely/host/wifi.h"
#include "corely/port/https.h"
#include "corely/port/ota.h"
#include "corely/port/power.h"
#include "corely/port/sntp.h"
#include "corely/port/wifi.h"
#include "corely/status.h"
#include "unity.h"

static corely_wifi_event_t wifi;
static corely_https_result_t result;
static unsigned results;
static int64_t told;
static uint8_t out[16];
static char date[16];
static uint8_t sunk[16];
static size_t sunk_length;

static void hear_wifi(void *context, const corely_wifi_event_t *event)
{
    (void)context;
    wifi = *event;
}

static void hear_https(void *context, const corely_https_result_t *given)
{
    (void)context;
    result = *given;
    results++;
}

static corely_status_t sink(void *context, const uint8_t *data, size_t length)
{
    (void)context;
    memcpy(&sunk[sunk_length], data, length);
    sunk_length += length;
    return CORELY_OK;
}

static void hear_sntp(void *context, int64_t unix_seconds)
{
    (void)context;
    told = unix_seconds;
}

void setUp(void)
{
    const corely_wifi_config_t config = {hear_wifi, NULL};

    corely_host_https_reset();
    corely_host_ota_reset();
    corely_host_power_reset();
    corely_host_sntp_reset();
    corely_host_wifi_reset();
    TEST_ASSERT_EQUAL(CORELY_OK, corely_wifi_init(&config));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_https_init("roots", 5U));
    results = 0U;
    told = 0;
    sunk_length = 0U;
}

void tearDown(void)
{
}

static corely_status_t join(void)
{
    const corely_wifi_join_t home = {"home", 4U, "secret", 6U, 15000U};

    return corely_wifi_join(&home);
}

static void test_wifi_is_joined_lost_and_left(void)
{
    char ssid[CORELY_WIFI_SSID_MAX + 1U];
    char password[CORELY_WIFI_PASSWORD_MAX + 1U];
    char ip[CORELY_WIFI_IP_MAX + 1U];
    int8_t rssi = 0;

    TEST_ASSERT_EQUAL(CORELY_E_NO_LINK, corely_wifi_ip(ip));
    TEST_ASSERT_EQUAL(CORELY_OK, join());
    TEST_ASSERT_EQUAL(CORELY_E_STATE, join());
    TEST_ASSERT_TRUE(corely_host_wifi_joining(ssid, password));
    TEST_ASSERT_EQUAL_STRING("home", ssid);
    TEST_ASSERT_EQUAL_STRING("secret", password);
    TEST_ASSERT_EQUAL(CORELY_OK, corely_host_wifi_joined(true, -50));
    TEST_ASSERT_EQUAL(CORELY_WIFI_JOINED, wifi.signal);
    TEST_ASSERT_EQUAL(CORELY_OK, corely_wifi_ip(ip));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_wifi_rssi(&rssi));
    TEST_ASSERT_EQUAL_INT8(-50, rssi);
    corely_host_wifi_lose();
    TEST_ASSERT_EQUAL(CORELY_WIFI_LOST, wifi.signal);
    TEST_ASSERT_EQUAL(CORELY_E_NO_LINK, corely_wifi_rssi(&rssi));
    TEST_ASSERT_EQUAL(CORELY_OK, join());
    TEST_ASSERT_EQUAL(CORELY_OK, corely_host_wifi_joined(false, 0));
    TEST_ASSERT_EQUAL(CORELY_WIFI_JOIN_FAILED, wifi.signal);
    TEST_ASSERT_EQUAL(CORELY_OK, join());
    TEST_ASSERT_EQUAL(CORELY_OK, corely_wifi_leave());
    TEST_ASSERT_EQUAL(CORELY_E_STATE, corely_host_wifi_joined(true, 0));
}

static void test_wifi_finds_no_more_networks_than_there_is_room_for(void)
{
    const corely_wifi_network_t found[3] = {
        {.ssid = "a", .length = 1U}, {.ssid = "b", .length = 1U}, {.ssid = "c", .length = 1U}};
    corely_wifi_network_t kept[2];

    TEST_ASSERT_EQUAL(CORELY_E_STATE, corely_host_wifi_scanned(found, 3U));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_wifi_scan(NULL, 2U));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_wifi_scan(kept, 2U));
    TEST_ASSERT_EQUAL(CORELY_E_STATE, corely_wifi_scan(kept, 2U));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_host_wifi_scanned(found, 3U));
    TEST_ASSERT_EQUAL(CORELY_WIFI_SCANNED, wifi.signal);
    TEST_ASSERT_EQUAL_size_t(2U, wifi.count);
    TEST_ASSERT_EQUAL_CHAR('b', kept[1].ssid[0]);
}

static void test_wifi_does_nothing_before_it_is_started(void)
{
    corely_wifi_network_t kept[1];

    corely_host_wifi_reset();
    TEST_ASSERT_EQUAL(CORELY_E_STATE, join());
    TEST_ASSERT_EQUAL(CORELY_E_STATE, corely_wifi_scan(kept, 1U));
    TEST_ASSERT_EQUAL(CORELY_E_STATE, corely_wifi_leave());
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_wifi_init(NULL));
}

static corely_https_request_t request(void)
{
    static const corely_https_wanted_t wanted[] = {{"Date", date, sizeof(date)}};
    const corely_https_request_t made = {.method = "GET",
                                         .url = "https://api.example/",
                                         .wanted = wanted,
                                         .wanted_count = 1U,
                                         .out = out,
                                         .capacity = sizeof(out),
                                         .callback = hear_https,
                                         .timeout_ms = 10000U};

    return made;
}

static void test_https_answers_one_request_at_a_time(void)
{
    static const corely_https_header_t headers[] = {{"date", "today"}};
    const corely_host_https_answer_t answer = {.code = 200U,
                                               .headers = headers,
                                               .header_count = 1U,
                                               .body = (const uint8_t *)"hello",
                                               .body_length = 5U};
    const corely_https_request_t made = request();

    TEST_ASSERT_NULL(corely_host_https_request());
    TEST_ASSERT_EQUAL(CORELY_E_STATE, corely_host_https_answer(&answer));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_https_start(&made));
    TEST_ASSERT_EQUAL(CORELY_E_STATE, corely_https_start(&made));
    TEST_ASSERT_EQUAL_STRING("GET", corely_host_https_request()->method);
    TEST_ASSERT_EQUAL(CORELY_OK, corely_host_https_answer(&answer));
    TEST_ASSERT_EQUAL_UINT16(200U, result.code);
    TEST_ASSERT_EQUAL_size_t(5U, result.length);
    TEST_ASSERT_EQUAL_MEMORY("hello", out, 5U);
    TEST_ASSERT_EQUAL_STRING("today", date);
    TEST_ASSERT_EQUAL(CORELY_OK, corely_https_start(&made));
}

static void test_https_with_no_answer_or_one_too_long(void)
{
    const corely_host_https_answer_t none = {.status = CORELY_E_TIMEOUT};
    const corely_host_https_answer_t lengthy = {
        .code = 200U, .body = (const uint8_t *)"longer than sixteen", .body_length = 19U};
    const corely_https_request_t made = request();

    TEST_ASSERT_EQUAL(CORELY_OK, corely_https_start(&made));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_host_https_answer(&none));
    TEST_ASSERT_EQUAL(CORELY_E_TIMEOUT, result.status);
    TEST_ASSERT_EQUAL_UINT16(0U, result.code);
    TEST_ASSERT_EQUAL(CORELY_OK, corely_https_start(&made));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_host_https_answer(&lengthy));
    TEST_ASSERT_EQUAL(CORELY_E_TOO_LARGE, result.status);
    TEST_ASSERT_EQUAL_STRING("", date);
    TEST_ASSERT_EQUAL_UINT(2U, results);
}

static void test_https_streams_to_a_sink(void)
{
    const corely_host_https_answer_t answer = {
        .code = 200U, .body = (const uint8_t *)"image", .body_length = 5U};
    corely_https_request_t made = request();

    made.out = NULL;
    made.sink = sink;
    TEST_ASSERT_EQUAL(CORELY_OK, corely_https_start(&made));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_host_https_answer(&answer));
    TEST_ASSERT_EQUAL_size_t(5U, sunk_length);
    TEST_ASSERT_EQUAL_MEMORY("image", sunk, 5U);
}

static void test_https_refuses_a_request_with_no_limit_or_nowhere_to_put_it(void)
{
    corely_https_request_t made = request();

    made.timeout_ms = 0U;
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_https_start(&made));
    made = request();
    made.out = NULL;
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_https_start(&made));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_https_init(NULL, 0U));
    corely_host_https_reset();
    made = request();
    TEST_ASSERT_EQUAL(CORELY_E_STATE, corely_https_start(&made));
}

static void test_sntp_answers_once_for_each_ask(void)
{
    TEST_ASSERT_EQUAL(CORELY_E_STATE, corely_host_sntp_answer(5));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_sntp_ask(NULL, NULL));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_sntp_ask(hear_sntp, NULL));
    TEST_ASSERT_TRUE(corely_host_sntp_asked());
    TEST_ASSERT_EQUAL(CORELY_OK, corely_host_sntp_answer(1796000000));
    TEST_ASSERT_EQUAL_INT64(1796000000, told);
    TEST_ASSERT_FALSE(corely_host_sntp_asked());
}

static void install(void)
{
    uint8_t read_back[4];

    TEST_ASSERT_EQUAL(CORELY_OK, corely_ota_begin(4U));
    TEST_ASSERT_EQUAL(CORELY_E_STATE, corely_ota_finish());
    TEST_ASSERT_EQUAL(CORELY_OK, corely_ota_write((const uint8_t *)"abcd", 4U));
    TEST_ASSERT_EQUAL(CORELY_E_TOO_LARGE, corely_ota_write((const uint8_t *)"e", 1U));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_ota_read(0U, read_back, 4U));
    TEST_ASSERT_EQUAL_MEMORY("abcd", read_back, 4U);
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_ota_read(1U, read_back, 4U));
    TEST_ASSERT_EQUAL(CORELY_E_STATE, corely_ota_try("update"));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_ota_finish());
    TEST_ASSERT_EQUAL(CORELY_OK, corely_ota_try("update"));
    TEST_ASSERT_EQUAL(CORELY_HOST_POWER_RESTARTED, corely_host_power_state());
    corely_host_ota_restart();
    TEST_ASSERT_TRUE(corely_ota_on_trial());
    TEST_ASSERT_EQUAL_UINT32(1U, corely_host_ota_running());
}

static void test_an_image_that_is_confirmed_stays(void)
{
    install();
    TEST_ASSERT_EQUAL(CORELY_E_STATE, corely_ota_begin(4U));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_ota_confirm());
    TEST_ASSERT_EQUAL(CORELY_E_STATE, corely_ota_confirm());
    corely_host_ota_restart();
    TEST_ASSERT_EQUAL_UINT32(1U, corely_host_ota_running());
}

static void test_an_image_that_restarts_on_trial_goes_back(void)
{
    install();
    corely_ota_roll_back("rollback");
    TEST_ASSERT_EQUAL_STRING("rollback", corely_power_reason());
    corely_host_ota_restart();
    TEST_ASSERT_FALSE(corely_ota_on_trial());
    TEST_ASSERT_EQUAL_UINT32(0U, corely_host_ota_running());
}

static void test_an_image_that_does_not_fit_or_cannot_be_written(void)
{
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_ota_begin(0U));
    TEST_ASSERT_EQUAL(CORELY_E_TOO_LARGE, corely_ota_begin(corely_ota_slot_bytes() + 1U));
    TEST_ASSERT_EQUAL(CORELY_E_STATE, corely_ota_write(out, 1U));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_ota_begin(4U));
    corely_host_ota_fail(true);
    TEST_ASSERT_EQUAL(CORELY_E_IO, corely_ota_write(out, 1U));
    TEST_ASSERT_EQUAL(CORELY_E_IO, corely_ota_begin(4U));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_wifi_is_joined_lost_and_left);
    RUN_TEST(test_wifi_finds_no_more_networks_than_there_is_room_for);
    RUN_TEST(test_wifi_does_nothing_before_it_is_started);
    RUN_TEST(test_https_answers_one_request_at_a_time);
    RUN_TEST(test_https_with_no_answer_or_one_too_long);
    RUN_TEST(test_https_streams_to_a_sink);
    RUN_TEST(test_https_refuses_a_request_with_no_limit_or_nowhere_to_put_it);
    RUN_TEST(test_sntp_answers_once_for_each_ask);
    RUN_TEST(test_an_image_that_is_confirmed_stays);
    RUN_TEST(test_an_image_that_restarts_on_trial_goes_back);
    RUN_TEST(test_an_image_that_does_not_fit_or_cannot_be_written);
    return UNITY_END();
}
