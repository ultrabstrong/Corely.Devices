#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "../ring/fake_flash.h"
#include "corely/logring.h"
#include "corely/ring.h"
#include "corely/status.h"
#include "unity.h"

static corely_ring_t ring;
static char text[256];

void setUp(void)
{
    const corely_ring_config_t config = flash_config(64U);

    flash_reset();
    TEST_ASSERT_EQUAL(CORELY_OK, corely_ring_open(&ring, &config));
}

void tearDown(void)
{
}

static void append(const char *line)
{
    TEST_ASSERT_EQUAL(CORELY_OK, corely_logring_append(&ring, line, strlen(line)));
}

static const char *read_all(void)
{
    uint32_t start = corely_logring_start(&ring);
    size_t length = corely_logring_end(&ring) - start;
    size_t kept = 0U;

    TEST_ASSERT_LESS_THAN_size_t(sizeof(text), length);
    TEST_ASSERT_EQUAL(CORELY_OK, corely_logring_read(&ring, start, text, length));
    for (size_t i = 0U; i < length; i++)
    {
        if ((text[i] != '\n') || ((kept > 0U) && (text[kept - 1U] != '\n')))
        {
            text[kept] = text[i];
            kept++;
        }
    }
    text[kept] = '\0';
    return text;
}

static void test_lines_read_back_in_order(void)
{
    append("one");
    append("");
    append("two");
    TEST_ASSERT_EQUAL_STRING("one\ntwo\n", read_all());
}

static void test_a_line_takes_as_many_records_as_it_needs_and_always_ends(void)
{
    char line[62];

    memset(line, 'a', sizeof(line));
    line[61] = '\0';
    append(line);
    append("next");
    TEST_ASSERT_EQUAL_UINT32(3U, ring.next);
    const char *all = read_all();
    TEST_ASSERT_EQUAL_MEMORY(line, all, 61U);
    TEST_ASSERT_EQUAL_STRING("\nnext\n", &all[61]);
}

static void test_a_read_may_start_anywhere(void)
{
    append("abcdef");
    TEST_ASSERT_EQUAL(CORELY_OK, corely_logring_read(&ring, 2U, text, 5U));
    TEST_ASSERT_EQUAL_MEMORY("cdef\n", text, 5U);
    append("ghi");
    TEST_ASSERT_EQUAL(CORELY_OK, corely_logring_read(&ring, 60U, text, 4U));
    TEST_ASSERT_EQUAL_MEMORY("\nghi", text, 4U);
}

static void test_a_lost_record_reads_as_empty_lines(void)
{
    append("one");
    append("two");
    append("three");
    flash_bytes[CORELY_RING_HEADER_BYTES + 64U + 1U] ^= 1U;
    TEST_ASSERT_EQUAL_STRING("one\nthree\n", read_all());
}

static void test_failures_come_back(void)
{
    append("one");
    flash_fails_reads = true;
    TEST_ASSERT_EQUAL(CORELY_E_IO, corely_logring_read(&ring, 0U, text, 4U));
    flash_fails_reads = false;
    flash_off = true;
    TEST_ASSERT_EQUAL(CORELY_E_IO, corely_logring_append(&ring, "two", 3U));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_logring_append(&ring, NULL, 3U));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_logring_read(&ring, 0U, NULL, 4U));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_lines_read_back_in_order);
    RUN_TEST(test_a_line_takes_as_many_records_as_it_needs_and_always_ends);
    RUN_TEST(test_a_read_may_start_anywhere);
    RUN_TEST(test_a_lost_record_reads_as_empty_lines);
    RUN_TEST(test_failures_come_back);
    return UNITY_END();
}
