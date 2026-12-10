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

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_lower_changes_capitals_and_nothing_else);
    return UNITY_END();
}
