#include <stddef.h>
#include <string.h>

#include "corely/dl_text.h"
#include "unity.h"

void setUp(void)
{
}

void tearDown(void)
{
}

static void test_lower_changes_capitals_and_nothing_else(void)
{
    TEST_ASSERT_EQUAL_CHAR('a', dl_text_lower('A'));
    TEST_ASSERT_EQUAL_CHAR('z', dl_text_lower('Z'));
    TEST_ASSERT_EQUAL_CHAR('m', dl_text_lower('m'));
    TEST_ASSERT_EQUAL_CHAR('@', dl_text_lower('@'));
    TEST_ASSERT_EQUAL_CHAR('[', dl_text_lower('['));
    TEST_ASSERT_EQUAL_CHAR('9', dl_text_lower('9'));
    TEST_ASSERT_EQUAL_CHAR((char)0xC3, dl_text_lower((char)0xC3));
}

static void test_of_measures_up_to_the_most(void)
{
    static char longest[DL_TEXT_MOST + 8U];

    memset(longest, 'a', sizeof(longest));
    TEST_ASSERT_EQUAL_size_t(3U, dl_text_of("abc").length);
    TEST_ASSERT_EQUAL_size_t(0U, dl_text_of("").length);
    TEST_ASSERT_EQUAL_size_t(0U, dl_text_of(NULL).length);
    TEST_ASSERT_EQUAL_size_t(DL_TEXT_MOST, dl_text_of(longest).length);
}

static void test_is_matches_the_whole_text_only(void)
{
    TEST_ASSERT_TRUE(dl_text_is(dl_text_of("abc"), "abc"));
    TEST_ASSERT_FALSE(dl_text_is(dl_text_of("abc"), "abd"));
    TEST_ASSERT_FALSE(dl_text_is(dl_text_of("abc"), "abcd"));
    TEST_ASSERT_FALSE(dl_text_is(dl_text_of(NULL), ""));
    TEST_ASSERT_FALSE(dl_text_is(dl_text_of(""), NULL));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_lower_changes_capitals_and_nothing_else);
    RUN_TEST(test_of_measures_up_to_the_most);
    RUN_TEST(test_is_matches_the_whole_text_only);
    return UNITY_END();
}
