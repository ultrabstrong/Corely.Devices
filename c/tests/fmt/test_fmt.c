#include <string.h>

#include "corely/fmt.h"
#include "unity.h"

static char out[8];

void setUp(void)
{
    memset(out, 'x', sizeof(out));
}

void tearDown(void)
{
}

static void test_fmt_writes_the_text_and_its_length_for_text_that_fits(void)
{
    size_t written = 0U;

    TEST_ASSERT_EQUAL(CORELY_OK, corely_fmt(out, sizeof(out), &written, "#%u %s", 12U, "ok"));

    TEST_ASSERT_EQUAL_STRING("#12 ok", out);
    TEST_ASSERT_EQUAL_size_t(6U, written);
}

static void test_fmt_fills_exactly_for_text_one_shorter_than_the_capacity(void)
{
    TEST_ASSERT_EQUAL(CORELY_OK, corely_fmt(out, sizeof(out), NULL, "%s", "1234567"));

    TEST_ASSERT_EQUAL_STRING("1234567", out);
}

static void test_fmt_is_too_large_and_leaves_an_empty_string_for_text_that_does_not_fit(void)
{
    size_t written = 99U;

    TEST_ASSERT_EQUAL(CORELY_E_TOO_LARGE, corely_fmt(out, sizeof(out), &written, "%s", "12345678"));

    TEST_ASSERT_EQUAL_STRING("", out);
    TEST_ASSERT_EQUAL_size_t(99U, written);
}

static void test_fmt_is_invalid_for_no_output(void)
{
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_fmt(NULL, sizeof(out), NULL, "%s", "a"));
}

static void test_fmt_is_invalid_for_no_capacity(void)
{
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_fmt(out, 0U, NULL, "%s", "a"));
    TEST_ASSERT_EQUAL_CHAR('x', out[0]);
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_fmt_writes_the_text_and_its_length_for_text_that_fits);
    RUN_TEST(test_fmt_fills_exactly_for_text_one_shorter_than_the_capacity);
    RUN_TEST(test_fmt_is_too_large_and_leaves_an_empty_string_for_text_that_does_not_fit);
    RUN_TEST(test_fmt_is_invalid_for_no_output);
    RUN_TEST(test_fmt_is_invalid_for_no_capacity);
    return UNITY_END();
}
