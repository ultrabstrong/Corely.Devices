#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "conformance.h"
#include "corely/dl_frame.h"
#include "corely/status.h"
#include "unity.h"

#define CAPACITY 716U

static uint8_t storage[CAPACITY];
static uint8_t sent[CAPACITY + 8U];
static dl_frame_t frame;

void setUp(void)
{
    memset(sent, 'a', sizeof(sent));
    TEST_ASSERT_EQUAL(CORELY_OK, dl_frame_init(&frame, storage, sizeof(storage)));
}

void tearDown(void)
{
}

static size_t feed(const char *text)
{
    size_t used = 0U;

    TEST_ASSERT_EQUAL(CORELY_OK, dl_frame_feed(&frame, (const uint8_t *)text, strlen(text), &used));
    return used;
}

static void assert_line(const char *expected)
{
    TEST_ASSERT_TRUE(frame.complete);
    TEST_ASSERT_EQUAL_size_t(strlen(expected), frame.length);
    TEST_ASSERT_EQUAL_MEMORY(expected, frame.line, frame.length);
}

static void test_a_line_in_one_write_is_complete(void)
{
    TEST_ASSERT_EQUAL_size_t(8U, feed("{\"op\":1\n"));
    assert_line("{\"op\":1");
}

static void test_a_line_split_across_writes_is_joined(void)
{
    feed("{\"op\"");
    TEST_ASSERT_FALSE(frame.complete);
    feed(":1}");
    TEST_ASSERT_FALSE(frame.complete);
    feed("\n");
    assert_line("{\"op\":1}");
}

static void test_two_lines_in_one_write_come_one_at_a_time(void)
{
    const char *both = "first\nsecond\n";

    size_t used = feed(both);
    TEST_ASSERT_EQUAL_size_t(6U, used);
    assert_line("first");
    TEST_ASSERT_EQUAL_size_t(7U, feed(&both[used]));
    assert_line("second");
}

static void test_blank_lines_are_skipped(void)
{
    TEST_ASSERT_EQUAL_size_t(5U, feed("\n\n\nx\n"));
    assert_line("x");
}

static void test_the_unsealed_limit_is_the_one_in_the_conformance_cases(void)
{
    TEST_ASSERT_EQUAL_size_t(CASE_SEALED_MAX_REQUEST, frame.limit);
}

static void test_a_line_at_the_limit_is_taken(void)
{
    size_t used = 0U;

    sent[DL_FRAME_LINE_MAX] = '\n';
    TEST_ASSERT_EQUAL(CORELY_OK, dl_frame_feed(&frame, sent, DL_FRAME_LINE_MAX + 1U, &used));
    TEST_ASSERT_EQUAL_size_t(DL_FRAME_LINE_MAX + 1U, used);
    TEST_ASSERT_TRUE(frame.complete);
    TEST_ASSERT_EQUAL_size_t(DL_FRAME_LINE_MAX, frame.length);
}

static void test_a_line_over_the_limit_is_refused_once_and_the_next_is_read(void)
{
    size_t used = 0U;

    TEST_ASSERT_EQUAL(CORELY_OK, dl_frame_feed(&frame, sent, DL_FRAME_LINE_MAX + 1U, &used));
    TEST_ASSERT_FALSE(frame.complete);
    TEST_ASSERT_EQUAL(CORELY_OK, dl_frame_feed(&frame, sent, sizeof(sent), &used));
    TEST_ASSERT_FALSE(frame.complete);
    TEST_ASSERT_EQUAL(CORELY_E_TOO_LARGE,
                      dl_frame_feed(&frame, (const uint8_t *)"\nnext\n", 6U, &used));
    TEST_ASSERT_TRUE(frame.complete);
    TEST_ASSERT_EQUAL_size_t(1U, used);
    feed("next\n");
    assert_line("next");
}

static void test_a_raised_limit_takes_a_longer_line(void)
{
    size_t used = 0U;

    TEST_ASSERT_EQUAL(CORELY_OK, dl_frame_set_limit(&frame, CAPACITY));
    sent[CAPACITY] = '\n';
    TEST_ASSERT_EQUAL(CORELY_OK, dl_frame_feed(&frame, sent, CAPACITY + 1U, &used));
    TEST_ASSERT_TRUE(frame.complete);
    TEST_ASSERT_EQUAL_size_t(CAPACITY, frame.length);
}

static void test_a_reset_forgets_a_part_line(void)
{
    feed("half");
    dl_frame_reset(&frame);
    feed("whole\n");
    assert_line("whole");
}

static void test_a_small_buffer_lowers_the_limit(void)
{
    size_t used = 0U;

    TEST_ASSERT_EQUAL(CORELY_OK, dl_frame_init(&frame, storage, 4U));
    TEST_ASSERT_EQUAL(CORELY_E_TOO_LARGE,
                      dl_frame_feed(&frame, (const uint8_t *)"12345\n", 6U, &used));
    TEST_ASSERT_EQUAL_size_t(4U, frame.length);
}

static void test_bad_arguments_are_refused(void)
{
    size_t used = 0U;

    TEST_ASSERT_EQUAL(CORELY_E_INVALID, dl_frame_init(NULL, storage, 4U));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, dl_frame_init(&frame, NULL, 4U));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, dl_frame_init(&frame, storage, 0U));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, dl_frame_set_limit(NULL, 4U));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, dl_frame_set_limit(&frame, 0U));
    TEST_ASSERT_EQUAL(CORELY_E_TOO_LARGE, dl_frame_set_limit(&frame, CAPACITY + 1U));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, dl_frame_feed(NULL, sent, 1U, &used));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, dl_frame_feed(&frame, NULL, 1U, &used));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, dl_frame_feed(&frame, sent, 1U, NULL));
    TEST_ASSERT_EQUAL(CORELY_OK, dl_frame_feed(&frame, NULL, 0U, &used));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_a_line_in_one_write_is_complete);
    RUN_TEST(test_a_line_split_across_writes_is_joined);
    RUN_TEST(test_two_lines_in_one_write_come_one_at_a_time);
    RUN_TEST(test_blank_lines_are_skipped);
    RUN_TEST(test_the_unsealed_limit_is_the_one_in_the_conformance_cases);
    RUN_TEST(test_a_line_at_the_limit_is_taken);
    RUN_TEST(test_a_line_over_the_limit_is_refused_once_and_the_next_is_read);
    RUN_TEST(test_a_raised_limit_takes_a_longer_line);
    RUN_TEST(test_a_reset_forgets_a_part_line);
    RUN_TEST(test_a_small_buffer_lowers_the_limit);
    RUN_TEST(test_bad_arguments_are_refused);
    return UNITY_END();
}
