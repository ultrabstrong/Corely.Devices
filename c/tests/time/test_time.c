#include "corely/time.h"
#include "unity.h"

void setUp(void)
{
}

void tearDown(void)
{
}

static void test_ms_since_is_the_difference_for_a_later_time(void)
{
    TEST_ASSERT_EQUAL_UINT32(250U, corely_ms_since(1250U, 1000U));
}

static void test_ms_since_survives_wrap_around_for_a_time_past_the_wrap(void)
{
    TEST_ASSERT_EQUAL_UINT32(20U, corely_ms_since(10U, UINT32_MAX - 9U));
}

static void test_ms_elapsed_is_false_for_less_than_the_duration(void)
{
    TEST_ASSERT_FALSE(corely_ms_elapsed(1099U, 1000U, 100U));
}

static void test_ms_elapsed_is_true_for_exactly_the_duration(void)
{
    TEST_ASSERT_TRUE(corely_ms_elapsed(1100U, 1000U, 100U));
}

static void test_ms_elapsed_is_true_across_wrap_around_for_a_duration_that_passed(void)
{
    TEST_ASSERT_TRUE(corely_ms_elapsed(50U, UINT32_MAX - 49U, 100U));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_ms_since_is_the_difference_for_a_later_time);
    RUN_TEST(test_ms_since_survives_wrap_around_for_a_time_past_the_wrap);
    RUN_TEST(test_ms_elapsed_is_false_for_less_than_the_duration);
    RUN_TEST(test_ms_elapsed_is_true_for_exactly_the_duration);
    RUN_TEST(test_ms_elapsed_is_true_across_wrap_around_for_a_duration_that_passed);
    return UNITY_END();
}
