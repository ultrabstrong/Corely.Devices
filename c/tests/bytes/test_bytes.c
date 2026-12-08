#include <string.h>

#include "corely/bytes.h"
#include "unity.h"

static uint8_t storage[8];
static corely_bytes_t bytes;

void setUp(void)
{
    memset(storage, 0xAA, sizeof(storage));
    corely_bytes_init(&bytes, storage, sizeof(storage));
}

void tearDown(void)
{
}

static void test_init_is_empty_with_the_whole_capacity_free_for_new_storage(void)
{
    TEST_ASSERT_EQUAL_size_t(0U, bytes.length);
    TEST_ASSERT_EQUAL_size_t(sizeof(storage), corely_bytes_free(&bytes));
}

static void test_init_has_no_capacity_for_no_storage(void)
{
    corely_bytes_init(&bytes, NULL, 16U);

    TEST_ASSERT_EQUAL_size_t(0U, corely_bytes_free(&bytes));
    TEST_ASSERT_EQUAL(CORELY_E_TOO_LARGE, corely_bytes_append_byte(&bytes, 1U));
}

static void test_append_keeps_the_bytes_in_order_for_two_appends(void)
{
    const uint8_t first[] = {1U, 2U};
    const uint8_t second[] = {3U};

    TEST_ASSERT_EQUAL(CORELY_OK, corely_bytes_append(&bytes, first, sizeof(first)));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_bytes_append(&bytes, second, sizeof(second)));

    const uint8_t expected[] = {1U, 2U, 3U};
    TEST_ASSERT_TRUE(corely_bytes_equal(&bytes, expected, sizeof(expected)));
}

static void test_append_fills_exactly_for_data_the_size_of_the_free_space(void)
{
    const uint8_t data[8] = {0};

    TEST_ASSERT_EQUAL(CORELY_OK, corely_bytes_append(&bytes, data, sizeof(data)));
    TEST_ASSERT_EQUAL_size_t(0U, corely_bytes_free(&bytes));
}

static void test_append_is_too_large_and_changes_nothing_for_data_past_the_free_space(void)
{
    const uint8_t data[9] = {0};

    TEST_ASSERT_EQUAL(CORELY_E_TOO_LARGE, corely_bytes_append(&bytes, data, sizeof(data)));
    TEST_ASSERT_EQUAL_size_t(0U, bytes.length);
    TEST_ASSERT_EQUAL_HEX8(0xAA, storage[0]);
}

static void test_append_is_invalid_for_no_data_with_a_length(void)
{
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_bytes_append(&bytes, NULL, 1U));
}

static void test_append_is_ok_for_nothing(void)
{
    TEST_ASSERT_EQUAL(CORELY_OK, corely_bytes_append(&bytes, NULL, 0U));
    TEST_ASSERT_EQUAL_size_t(0U, bytes.length);
}

static void test_append_byte_adds_one_byte_for_a_value(void)
{
    TEST_ASSERT_EQUAL(CORELY_OK, corely_bytes_append_byte(&bytes, 0x42U));

    const uint8_t expected[] = {0x42U};
    TEST_ASSERT_TRUE(corely_bytes_equal(&bytes, expected, sizeof(expected)));
}

static void test_clear_empties_for_a_full_buffer(void)
{
    const uint8_t data[8] = {0};
    TEST_ASSERT_EQUAL(CORELY_OK, corely_bytes_append(&bytes, data, sizeof(data)));

    corely_bytes_clear(&bytes);

    TEST_ASSERT_EQUAL_size_t(sizeof(storage), corely_bytes_free(&bytes));
}

static void test_drop_front_keeps_the_rest_for_part_of_the_bytes(void)
{
    const uint8_t data[] = {1U, 2U, 3U, 4U};
    TEST_ASSERT_EQUAL(CORELY_OK, corely_bytes_append(&bytes, data, sizeof(data)));

    TEST_ASSERT_EQUAL(CORELY_OK, corely_bytes_drop_front(&bytes, 3U));

    const uint8_t expected[] = {4U};
    TEST_ASSERT_TRUE(corely_bytes_equal(&bytes, expected, sizeof(expected)));
}

static void test_drop_front_empties_for_every_byte(void)
{
    const uint8_t data[] = {1U, 2U};
    TEST_ASSERT_EQUAL(CORELY_OK, corely_bytes_append(&bytes, data, sizeof(data)));

    TEST_ASSERT_EQUAL(CORELY_OK, corely_bytes_drop_front(&bytes, 2U));

    TEST_ASSERT_EQUAL_size_t(0U, bytes.length);
}

static void test_drop_front_is_invalid_and_changes_nothing_for_more_than_there_is(void)
{
    const uint8_t data[] = {1U, 2U};
    TEST_ASSERT_EQUAL(CORELY_OK, corely_bytes_append(&bytes, data, sizeof(data)));

    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_bytes_drop_front(&bytes, 3U));

    TEST_ASSERT_TRUE(corely_bytes_equal(&bytes, data, sizeof(data)));
}

static void test_equal_is_false_for_a_different_length(void)
{
    const uint8_t data[] = {1U, 2U};
    TEST_ASSERT_EQUAL(CORELY_OK, corely_bytes_append(&bytes, data, 1U));

    TEST_ASSERT_FALSE(corely_bytes_equal(&bytes, data, sizeof(data)));
}

static void test_equal_is_false_for_different_content(void)
{
    const uint8_t data[] = {1U, 2U};
    const uint8_t other[] = {1U, 3U};
    TEST_ASSERT_EQUAL(CORELY_OK, corely_bytes_append(&bytes, data, sizeof(data)));

    TEST_ASSERT_FALSE(corely_bytes_equal(&bytes, other, sizeof(other)));
}

static void test_equal_is_true_for_two_empty_values(void)
{
    TEST_ASSERT_TRUE(corely_bytes_equal(&bytes, NULL, 0U));
}

static void test_equal_is_false_for_no_data_against_bytes(void)
{
    TEST_ASSERT_EQUAL(CORELY_OK, corely_bytes_append_byte(&bytes, 1U));

    TEST_ASSERT_FALSE(corely_bytes_equal(&bytes, NULL, 1U));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_init_is_empty_with_the_whole_capacity_free_for_new_storage);
    RUN_TEST(test_init_has_no_capacity_for_no_storage);
    RUN_TEST(test_append_keeps_the_bytes_in_order_for_two_appends);
    RUN_TEST(test_append_fills_exactly_for_data_the_size_of_the_free_space);
    RUN_TEST(test_append_is_too_large_and_changes_nothing_for_data_past_the_free_space);
    RUN_TEST(test_append_is_invalid_for_no_data_with_a_length);
    RUN_TEST(test_append_is_ok_for_nothing);
    RUN_TEST(test_append_byte_adds_one_byte_for_a_value);
    RUN_TEST(test_clear_empties_for_a_full_buffer);
    RUN_TEST(test_drop_front_keeps_the_rest_for_part_of_the_bytes);
    RUN_TEST(test_drop_front_empties_for_every_byte);
    RUN_TEST(test_drop_front_is_invalid_and_changes_nothing_for_more_than_there_is);
    RUN_TEST(test_equal_is_false_for_a_different_length);
    RUN_TEST(test_equal_is_false_for_different_content);
    RUN_TEST(test_equal_is_true_for_two_empty_values);
    RUN_TEST(test_equal_is_false_for_no_data_against_bytes);
    return UNITY_END();
}
