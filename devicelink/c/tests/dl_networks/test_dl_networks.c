#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "conformance.h"
#include "corely/dl_networks.h"
#include "corely/json.h"
#include "corely/status.h"
#include "unity.h"

static dl_networks_t networks;
static char written[1025];

void setUp(void)
{
    dl_networks_clear(&networks);
}

void tearDown(void)
{
}

static void add_bytes(const char *ssid, size_t length, int8_t rssi, bool open)
{
    dl_network_t found = {.length = length, .rssi = rssi, .open = open};

    memcpy(found.ssid, ssid, (length < sizeof(found.ssid)) ? length : sizeof(found.ssid));
    dl_networks_add(&networks, &found);
}

static void add(const char *ssid, int8_t rssi)
{
    add_bytes(ssid, strlen(ssid), rssi, false);
}

static void assert_at(size_t at, const char *ssid, int8_t rssi)
{
    TEST_ASSERT_LESS_THAN_size_t(networks.count, at);
    TEST_ASSERT_EQUAL_size_t(strlen(ssid), networks.list[at].length);
    TEST_ASSERT_EQUAL_MEMORY(ssid, networks.list[at].ssid, networks.list[at].length);
    TEST_ASSERT_EQUAL_INT(rssi, networks.list[at].rssi);
}

static corely_status_t write_into(size_t capacity)
{
    corely_json_writer_t writer;
    size_t length = 0U;

    corely_json_writer_init(&writer, written, capacity);
    TEST_ASSERT_EQUAL(CORELY_OK, corely_json_begin_object(&writer));
    corely_status_t status = dl_networks_write(&networks, &writer);
    if (status != CORELY_OK)
    {
        return status;
    }
    TEST_ASSERT_EQUAL(CORELY_OK, corely_json_end_object(&writer));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_json_writer_finish(&writer, &length));
    written[length] = '\0';
    return status;
}

static void test_the_strongest_of_each_name_is_kept_in_order(void)
{
    add("home", -70);
    add("cafe", -60);
    add("home", -48);
    add("cafe", -80);
    add("loft", -60);
    TEST_ASSERT_EQUAL_size_t(3U, networks.count);
    assert_at(0U, "home", -48);
    assert_at(1U, "cafe", -60);
    assert_at(2U, "loft", -60);
}

static void test_what_nobody_would_join_is_left_out(void)
{
    static const char too_long[] = "a name of more than thirty two by";

    add("", -40);
    add("\xff\xfe", -30);
    add("DIRECT-printer", -20);
    add("[LG_Washer]e670", -20);
    add("bad\nname", -20);
    add_bytes(too_long, strlen(too_long), -20, false);
    TEST_ASSERT_EQUAL_size_t(0U, networks.count);
    add("caf\xc3\xa9", -20);
    TEST_ASSERT_EQUAL_size_t(1U, networks.count);
}

static void test_only_the_twelve_strongest_are_kept(void)
{
    char name[2] = {'a', '\0'};

    for (int8_t i = 0; i < 20; i++)
    {
        name[0] = (char)('a' + i);
        add(name, (int8_t)(i - 90));
    }
    TEST_ASSERT_EQUAL_size_t(DL_NETWORKS_MAX, networks.count);
    assert_at(0U, "t", -71);
    assert_at(11U, "i", -82);
    add("weak", -82);
    assert_at(11U, "i", -82);
    add("i", -50);
    TEST_ASSERT_EQUAL_size_t(DL_NETWORKS_MAX, networks.count);
    assert_at(0U, "i", -50);
    assert_at(11U, "j", -81);
}

static void test_the_answer_is_the_frozen_one(void)
{
    add("home", -50);
    TEST_ASSERT_EQUAL(CORELY_OK, write_into(sizeof(written) - 1U));
    TEST_ASSERT_EQUAL_STRING("{\"networks\":[" CASE_SETUP_1_ANSWER_NETWORKS_0_JSON "]}", written);
    dl_networks_clear(&networks);
    add_bytes("cafe", 4U, -128, true);
    TEST_ASSERT_EQUAL(CORELY_OK, write_into(sizeof(written) - 1U));
    TEST_ASSERT_EQUAL_STRING("{\"networks\":[{\"ssid\":\"cafe\",\"rssi\":-128,\"open\":true}]}",
                             written);
}

static void test_no_networks_is_an_empty_list(void)
{
    TEST_ASSERT_EQUAL(CORELY_OK, write_into(sizeof(written) - 1U));
    TEST_ASSERT_EQUAL_STRING("{\"networks\":[]}", written);
    TEST_ASSERT_EQUAL(CORELY_E_TOO_LARGE, write_into(8U));
}

static void test_the_weakest_are_left_out_of_an_answer_with_no_room(void)
{
    char name[33];

    memset(name, '"', sizeof(name));
    name[32] = '\0';
    for (char i = 0; i < 12; i++)
    {
        name[0] = (char)('a' + i);
        add(name, (int8_t)-100);
    }
    TEST_ASSERT_EQUAL_size_t(DL_NETWORKS_MAX, networks.count);
    TEST_ASSERT_EQUAL(CORELY_OK, write_into(sizeof(written) - 1U));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_json_validate(written, strlen(written)));
    TEST_ASSERT_GREATER_THAN_size_t(850U, strlen(written));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_the_strongest_of_each_name_is_kept_in_order);
    RUN_TEST(test_what_nobody_would_join_is_left_out);
    RUN_TEST(test_only_the_twelve_strongest_are_kept);
    RUN_TEST(test_the_answer_is_the_frozen_one);
    RUN_TEST(test_no_networks_is_an_empty_list);
    RUN_TEST(test_the_weakest_are_left_out_of_an_answer_with_no_room);
    return UNITY_END();
}
