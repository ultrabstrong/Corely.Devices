#include <stdint.h>
#include <string.h>

#include "corely/crc.h"
#include "unity.h"

static const char check[] = "123456789";

void setUp(void)
{
}

void tearDown(void)
{
}

static void test_crc16_is_the_published_check_value(void)
{
    TEST_ASSERT_EQUAL_HEX16(0x29B1U, corely_crc16((const uint8_t *)check, strlen(check)));
    TEST_ASSERT_EQUAL_HEX16(0xFFFFU, corely_crc16(NULL, 0U));
}

static void test_crc32_is_the_published_check_value(void)
{
    TEST_ASSERT_EQUAL_HEX32(0xCBF43926U, corely_crc32((const uint8_t *)check, strlen(check)));
    TEST_ASSERT_EQUAL_HEX32(0U, corely_crc32(NULL, 0U));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_crc16_is_the_published_check_value);
    RUN_TEST(test_crc32_is_the_published_check_value);
    return UNITY_END();
}
