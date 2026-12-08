#include "corely/status.h"
#include "unity.h"

void setUp(void)
{
}

void tearDown(void)
{
}

static void test_status_name_is_ok_for_ok(void)
{
    TEST_ASSERT_EQUAL_STRING("ok", corely_status_name(CORELY_OK));
}

static void test_status_name_matches_the_protocol_for_each_error(void)
{
    TEST_ASSERT_EQUAL_STRING("invalid", corely_status_name(CORELY_E_INVALID));
    TEST_ASSERT_EQUAL_STRING("too_large", corely_status_name(CORELY_E_TOO_LARGE));
    TEST_ASSERT_EQUAL_STRING("full", corely_status_name(CORELY_E_FULL));
    TEST_ASSERT_EQUAL_STRING("not_found", corely_status_name(CORELY_E_NOT_FOUND));
    TEST_ASSERT_EQUAL_STRING("timeout", corely_status_name(CORELY_E_TIMEOUT));
    TEST_ASSERT_EQUAL_STRING("no_link", corely_status_name(CORELY_E_NO_LINK));
    TEST_ASSERT_EQUAL_STRING("io", corely_status_name(CORELY_E_IO));
    TEST_ASSERT_EQUAL_STRING("auth", corely_status_name(CORELY_E_AUTH));
    TEST_ASSERT_EQUAL_STRING("state", corely_status_name(CORELY_E_STATE));
    TEST_ASSERT_EQUAL_STRING("refused", corely_status_name(CORELY_E_REFUSED));
}

static void test_status_name_is_unknown_for_a_value_out_of_range(void)
{
    TEST_ASSERT_EQUAL_STRING("unknown", corely_status_name(CORELY_STATUS_COUNT));
    TEST_ASSERT_EQUAL_STRING("unknown", corely_status_name((corely_status_t)200));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_status_name_is_ok_for_ok);
    RUN_TEST(test_status_name_matches_the_protocol_for_each_error);
    RUN_TEST(test_status_name_is_unknown_for_a_value_out_of_range);
    return UNITY_END();
}
