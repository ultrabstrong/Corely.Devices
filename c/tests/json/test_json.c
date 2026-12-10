#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "corely/json.h"
#include "unity.h"

#define TOKENS 64U

static corely_json_token_t tokens[TOKENS];
static corely_json_doc_t doc;
static char out[64];
static corely_json_writer_t writer;

void setUp(void)
{
    memset(out, 'x', sizeof(out));
    corely_json_writer_init(&writer, out, sizeof(out));
}

void tearDown(void)
{
}

static corely_status_t validate(const char *text)
{
    return corely_json_validate(text, strlen(text));
}

static void parse(const char *text)
{
    TEST_ASSERT_EQUAL(CORELY_OK, corely_json_parse(&doc, text, strlen(text), tokens, TOKENS));
}

static void assert_written(const char *expected)
{
    size_t length = 0U;

    TEST_ASSERT_EQUAL(CORELY_OK, corely_json_writer_finish(&writer, &length));
    TEST_ASSERT_EQUAL_size_t(strlen(expected), length);
    TEST_ASSERT_EQUAL_MEMORY(expected, out, length);
}

static void test_validate_is_ok_for_every_kind_of_value(void)
{
    TEST_ASSERT_EQUAL(CORELY_OK, validate(" {\"a\": [1, -2.5e+3, 0, true, false, null, \"s\"],"
                                          " \"b\": {}, \"c\": []}\r\n"));
    TEST_ASSERT_EQUAL(CORELY_OK, validate("\"top\""));
    TEST_ASSERT_EQUAL(CORELY_OK, validate("-0.0E-0"));
}

static void test_validate_is_invalid_for_text_that_is_not_json(void)
{
    const char *bad[] = {"",        "{",       "{\"a\" 1}",   "[1 2]", "{\"a\":1,}",  "[1,]",
                         "{\"a\"}", "tru",     "01",          "1.",    ".5",          "1e",
                         "+1",      "NaN",     "[1]]",        "{]",    "\"a\" \"b\"", "{1:2}",
                         "nul",     "\"\\x\"", "\"\\u12G4\"", "'a'",   "[-]",         "{\"a\":}"};

    for (size_t i = 0U; i < (sizeof(bad) / sizeof(bad[0])); i++)
    {
        TEST_ASSERT_EQUAL_MESSAGE(CORELY_E_INVALID, validate(bad[i]), bad[i]);
    }
}

static void test_validate_is_invalid_for_bad_text_inside_strings(void)
{
    const char *bad[] = {"\"\x01\"",     "\"\xC0\xAF\"", "\"\xED\xA0\x80\"", "\"\xF5\x80\x80\x80\"",
                         "\"\xE2\x82\"", "\"\\ud800\"",  "\"\\udc00\"",      "\"\\ud800\\u0041\"",
                         "\"open"};

    for (size_t i = 0U; i < (sizeof(bad) / sizeof(bad[0])); i++)
    {
        TEST_ASSERT_EQUAL(CORELY_E_INVALID, validate(bad[i]));
    }
    TEST_ASSERT_EQUAL(CORELY_OK, validate("\"\xE2\x82\xAC \xF0\x9F\x90\x91 \\ud83d\\udc11\""));
}

static void test_validate_is_invalid_for_a_zero_byte(void)
{
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_json_validate("{}\0", 3U));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_json_validate("\"a\0b\"", 5U));
}

static void test_validate_is_too_large_for_nesting_past_the_limit(void)
{
    char deep[(CORELY_JSON_MAX_DEPTH + 1U) * 2U];

    memset(deep, '[', CORELY_JSON_MAX_DEPTH);
    memset(&deep[CORELY_JSON_MAX_DEPTH], ']', CORELY_JSON_MAX_DEPTH);
    TEST_ASSERT_EQUAL(CORELY_OK, corely_json_validate(deep, CORELY_JSON_MAX_DEPTH * 2U));

    memset(deep, '[', CORELY_JSON_MAX_DEPTH + 1U);
    memset(&deep[CORELY_JSON_MAX_DEPTH + 1U], ']', CORELY_JSON_MAX_DEPTH + 1U);
    TEST_ASSERT_EQUAL(CORELY_E_TOO_LARGE, corely_json_validate(deep, sizeof(deep)));
}

static void test_validate_is_too_large_for_text_past_the_limit(void)
{
    TEST_ASSERT_EQUAL(CORELY_E_TOO_LARGE, corely_json_validate("{}", CORELY_JSON_MAX_TEXT + 1U));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_json_validate(NULL, 2U));
}

static void test_parse_is_too_large_for_more_tokens_than_the_pool(void)
{
    const char *text = "[1,2,3]";

    TEST_ASSERT_EQUAL(CORELY_E_TOO_LARGE, corely_json_parse(&doc, text, strlen(text), tokens, 3U));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_json_parse(&doc, text, strlen(text), tokens, 4U));
}

static void test_parse_is_invalid_for_no_pool_or_bad_text(void)
{
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_json_parse(&doc, "{}", 2U, NULL, TOKENS));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_json_parse(&doc, "{,}", 3U, tokens, TOKENS));
    TEST_ASSERT_EQUAL_size_t(0U, doc.count);
}

static void test_type_names_each_value_for_a_mixed_array(void)
{
    parse("[{}, [], \"s\", -1, true, false, null]");

    TEST_ASSERT_EQUAL(CORELY_JSON_ARRAY, corely_json_type(&doc, 0U));
    TEST_ASSERT_EQUAL(CORELY_JSON_OBJECT, corely_json_type(&doc, 1U));
    TEST_ASSERT_EQUAL(CORELY_JSON_ARRAY, corely_json_type(&doc, 2U));
    TEST_ASSERT_EQUAL(CORELY_JSON_STRING, corely_json_type(&doc, 3U));
    TEST_ASSERT_EQUAL(CORELY_JSON_NUMBER, corely_json_type(&doc, 4U));
    TEST_ASSERT_EQUAL(CORELY_JSON_TRUE, corely_json_type(&doc, 5U));
    TEST_ASSERT_EQUAL(CORELY_JSON_FALSE, corely_json_type(&doc, 6U));
    TEST_ASSERT_EQUAL(CORELY_JSON_NULL, corely_json_type(&doc, 7U));
    TEST_ASSERT_EQUAL(CORELY_JSON_NULL, corely_json_type(&doc, 8U));
}

static void test_size_and_skip_step_over_nested_values(void)
{
    parse("{\"a\": {\"b\": [1, [2]]}, \"c\": 3}");

    TEST_ASSERT_EQUAL_size_t(2U, corely_json_size(&doc, 0U));
    TEST_ASSERT_EQUAL_size_t(0U, corely_json_size(&doc, 99U));
    TEST_ASSERT_EQUAL_size_t(8U, corely_json_skip(&doc, 2U));
    TEST_ASSERT_EQUAL_size_t(doc.count, corely_json_skip(&doc, 0U));
    TEST_ASSERT_EQUAL_size_t(doc.count, corely_json_skip(&doc, 99U));
}

static void test_member_walks_the_keys_in_order(void)
{
    corely_json_pair_t pair = {0U, 0U};
    char name[8];
    size_t length = 0U;

    parse("{\"a\": [1, 2], \"b\": 3}");

    TEST_ASSERT_EQUAL(CORELY_OK, corely_json_member(&doc, 0U, 1U, &pair));
    TEST_ASSERT_EQUAL(CORELY_OK,
                      corely_json_get_string(&doc, pair.key, name, sizeof(name), &length));
    TEST_ASSERT_EQUAL_MEMORY("b", name, length);
    TEST_ASSERT_EQUAL_size_t(pair.key + 1U, pair.value);
    TEST_ASSERT_EQUAL(CORELY_E_NOT_FOUND, corely_json_member(&doc, 0U, 2U, &pair));
    TEST_ASSERT_EQUAL(CORELY_E_NOT_FOUND, corely_json_member(&doc, 2U, 0U, &pair));
}

static void test_find_matches_an_escaped_key_and_misses_a_prefix(void)
{
    size_t value = 0U;
    int64_t number = 0;

    parse("{\"ab\": 1, \"\\u0061\\n\": 2, \"a\": 3}");

    TEST_ASSERT_EQUAL(CORELY_OK, corely_json_find(&doc, 0U, "a\n", 2U, &value));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_json_get_int64(&doc, value, &number));
    TEST_ASSERT_EQUAL_INT64(2, number);
    TEST_ASSERT_EQUAL(CORELY_OK, corely_json_find(&doc, 0U, "a", 1U, &value));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_json_get_int64(&doc, value, &number));
    TEST_ASSERT_EQUAL_INT64(3, number);
    TEST_ASSERT_EQUAL(CORELY_E_NOT_FOUND, corely_json_find(&doc, 0U, "abc", 3U, &value));
}

static void test_item_reaches_each_entry_past_nested_ones(void)
{
    size_t item = 0U;
    int64_t number = 0;

    parse("[[1, 2], {\"a\": [3]}, 4]");

    TEST_ASSERT_EQUAL(CORELY_OK, corely_json_item(&doc, 0U, 2U, &item));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_json_get_int64(&doc, item, &number));
    TEST_ASSERT_EQUAL_INT64(4, number);
    TEST_ASSERT_EQUAL(CORELY_E_NOT_FOUND, corely_json_item(&doc, 0U, 3U, &item));
    TEST_ASSERT_EQUAL(CORELY_E_NOT_FOUND, corely_json_item(&doc, 2U, 0U, &item));
}

static void test_get_string_decodes_every_escape(void)
{
    char text[32];
    size_t length = 0U;
    const char expected[] = "\"\\/\b\f\n\r\t\xE2\x82\xAC\xF0\x9F\x90\x91\x00";

    parse("\"\\\"\\\\\\/\\b\\f\\n\\r\\t\\u20AC\\uD83D\\uDC11\\u0000\"");

    TEST_ASSERT_EQUAL(CORELY_OK, corely_json_get_string(&doc, 0U, text, sizeof(text), &length));
    TEST_ASSERT_EQUAL_size_t(sizeof(expected) - 1U, length);
    TEST_ASSERT_EQUAL_MEMORY(expected, text, length);
}

static void test_get_string_is_too_large_or_invalid_when_it_cannot_fit(void)
{
    char text[3];
    size_t length = 0U;

    parse("[\"\\u00e9\\u00e9\", 1]");

    TEST_ASSERT_EQUAL(CORELY_E_TOO_LARGE,
                      corely_json_get_string(&doc, 1U, text, sizeof(text), &length));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID,
                      corely_json_get_string(&doc, 2U, text, sizeof(text), &length));
}

static void test_get_int64_reads_the_whole_range(void)
{
    int64_t number = 0;

    parse("[9223372036854775807, -9223372036854775808, -0, 9223372036854775808, 1.5, 1e2, \"1\"]");

    TEST_ASSERT_EQUAL(CORELY_OK, corely_json_get_int64(&doc, 1U, &number));
    TEST_ASSERT_EQUAL_INT64(INT64_MAX, number);
    TEST_ASSERT_EQUAL(CORELY_OK, corely_json_get_int64(&doc, 2U, &number));
    TEST_ASSERT_EQUAL_INT64(INT64_MIN, number);
    TEST_ASSERT_EQUAL(CORELY_OK, corely_json_get_int64(&doc, 3U, &number));
    TEST_ASSERT_EQUAL_INT64(0, number);
    TEST_ASSERT_EQUAL(CORELY_E_TOO_LARGE, corely_json_get_int64(&doc, 4U, &number));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_json_get_int64(&doc, 5U, &number));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_json_get_int64(&doc, 6U, &number));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_json_get_int64(&doc, 7U, &number));
}

static void test_get_bool_reads_true_and_false_only(void)
{
    bool value = false;

    parse("[true, false, null]");

    TEST_ASSERT_EQUAL(CORELY_OK, corely_json_get_bool(&doc, 1U, &value));
    TEST_ASSERT_TRUE(value);
    TEST_ASSERT_EQUAL(CORELY_OK, corely_json_get_bool(&doc, 2U, &value));
    TEST_ASSERT_FALSE(value);
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_json_get_bool(&doc, 3U, &value));
}

static void test_writer_builds_nested_values_with_commas(void)
{
    TEST_ASSERT_EQUAL(CORELY_OK, corely_json_begin_object(&writer));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_json_key(&writer, "a", 1U));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_json_begin_array(&writer));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_json_int(&writer, INT64_MIN));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_json_bool(&writer, true));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_json_bool(&writer, false));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_json_null(&writer));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_json_end_array(&writer));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_json_key(&writer, "b", 1U));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_json_int(&writer, 0));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_json_end_object(&writer));

    assert_written("{\"a\":[-9223372036854775808,true,false,null],\"b\":0}");
}

static void test_writer_escapes_quotes_and_control_bytes(void)
{
    const char value[] = "\"\\\b\f\n\r\t\x01\x7F\xE2\x82\xAC";

    TEST_ASSERT_EQUAL(CORELY_OK, corely_json_string(&writer, value, sizeof(value) - 1U));

    assert_written("\"\\\"\\\\\\b\\f\\n\\r\\t\\u0001\x7F\xE2\x82\xAC\"");
}

static void test_writer_output_reads_back_through_the_parser(void)
{
    size_t length = 0U;
    size_t value = 0U;
    char text[16];
    size_t text_length = 0U;

    TEST_ASSERT_EQUAL(CORELY_OK, corely_json_begin_object(&writer));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_json_key(&writer, "k\"", 2U));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_json_string(&writer, "v\x1F", 2U));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_json_end_object(&writer));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_json_writer_finish(&writer, &length));

    TEST_ASSERT_EQUAL(CORELY_OK, corely_json_parse(&doc, out, length, tokens, TOKENS));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_json_find(&doc, 0U, "k\"", 2U, &value));
    TEST_ASSERT_EQUAL(CORELY_OK,
                      corely_json_get_string(&doc, value, text, sizeof(text), &text_length));
    TEST_ASSERT_EQUAL_MEMORY("v\x1F", text, text_length);
}

static void test_writer_is_invalid_for_bad_utf8_or_no_text(void)
{
    size_t length = 0U;

    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_json_string(&writer, "\xC0\xAF", 2U));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_json_null(&writer));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_json_writer_finish(&writer, &length));

    corely_json_writer_init(&writer, out, sizeof(out));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_json_string(&writer, NULL, 1U));
}

static void test_writer_is_in_the_wrong_state_for_out_of_order_calls(void)
{
    size_t length = 0U;

    TEST_ASSERT_EQUAL(CORELY_E_STATE, corely_json_end_object(&writer));
    corely_json_writer_init(&writer, out, sizeof(out));
    TEST_ASSERT_EQUAL(CORELY_E_STATE, corely_json_key(&writer, "a", 1U));
    corely_json_writer_init(&writer, out, sizeof(out));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_json_begin_object(&writer));
    TEST_ASSERT_EQUAL(CORELY_E_STATE, corely_json_int(&writer, 1));
    corely_json_writer_init(&writer, out, sizeof(out));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_json_begin_array(&writer));
    TEST_ASSERT_EQUAL(CORELY_E_STATE, corely_json_end_object(&writer));
    corely_json_writer_init(&writer, out, sizeof(out));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_json_begin_object(&writer));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_json_key(&writer, "a", 1U));
    TEST_ASSERT_EQUAL(CORELY_E_STATE, corely_json_key(&writer, "b", 1U));
    corely_json_writer_init(&writer, out, sizeof(out));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_json_begin_array(&writer));
    TEST_ASSERT_EQUAL(CORELY_E_STATE, corely_json_writer_finish(&writer, &length));
    corely_json_writer_init(&writer, out, sizeof(out));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_json_int(&writer, 1));
    TEST_ASSERT_EQUAL(CORELY_E_STATE, corely_json_int(&writer, 2));
}

static void test_writer_is_too_large_and_stays_failed_for_output_past_the_buffer(void)
{
    char small[4];
    size_t length = 0U;

    corely_json_writer_init(&writer, small, sizeof(small));

    TEST_ASSERT_EQUAL(CORELY_E_TOO_LARGE, corely_json_string(&writer, "abcd", 4U));
    TEST_ASSERT_EQUAL(CORELY_E_TOO_LARGE, corely_json_writer_finish(&writer, &length));

    corely_json_writer_init(&writer, NULL, 8U);
    TEST_ASSERT_EQUAL(CORELY_E_TOO_LARGE, corely_json_null(&writer));
}

static void test_writer_is_too_large_for_nesting_past_the_limit(void)
{
    char deep[64];

    corely_json_writer_init(&writer, deep, sizeof(deep));
    for (size_t i = 0U; i < CORELY_JSON_MAX_DEPTH; i++)
    {
        TEST_ASSERT_EQUAL(CORELY_OK, corely_json_begin_array(&writer));
    }
    TEST_ASSERT_EQUAL(CORELY_E_TOO_LARGE, corely_json_begin_object(&writer));
}

static int64_t milli_of(const char *text, corely_status_t expected)
{
    int64_t thousandths = 0;

    char wrapped[48];
    size_t length = strlen(text);

    TEST_ASSERT_LESS_THAN_size_t(sizeof(wrapped) - 2U, length);
    wrapped[0] = '[';
    memcpy(&wrapped[1], text, length);
    wrapped[length + 1U] = ']';
    wrapped[length + 2U] = '\0';
    parse(wrapped);
    TEST_ASSERT_EQUAL_MESSAGE(expected, corely_json_get_milli(&doc, 1U, &thousandths), text);
    return thousandths;
}

static void test_get_milli_reads_any_number_in_thousandths(void)
{
    TEST_ASSERT_EQUAL_INT64(0, milli_of("0", CORELY_OK));
    TEST_ASSERT_EQUAL_INT64(0, milli_of("-0.0", CORELY_OK));
    TEST_ASSERT_EQUAL_INT64(2000, milli_of("2", CORELY_OK));
    TEST_ASSERT_EQUAL_INT64(1500, milli_of("1.5", CORELY_OK));
    TEST_ASSERT_EQUAL_INT64(-1035, milli_of("-1.035", CORELY_OK));
    TEST_ASSERT_EQUAL_INT64(1001, milli_of("1.0005", CORELY_OK));
    TEST_ASSERT_EQUAL_INT64(-1000, milli_of("-1.00049999", CORELY_OK));
    TEST_ASSERT_EQUAL_INT64(1, milli_of("0.0009", CORELY_OK));
    TEST_ASSERT_EQUAL_INT64(0, milli_of("0.00009", CORELY_OK));
    TEST_ASSERT_EQUAL_INT64(120000, milli_of("1.2e2", CORELY_OK));
    TEST_ASSERT_EQUAL_INT64(13, milli_of("1.25E-2", CORELY_OK));
    TEST_ASSERT_EQUAL_INT64(1000, milli_of("1e+0", CORELY_OK));
    TEST_ASSERT_EQUAL_INT64(0, milli_of("1e-99999999999", CORELY_OK));
    TEST_ASSERT_EQUAL_INT64(0, milli_of("0e99999", CORELY_OK));
    TEST_ASSERT_EQUAL_INT64(333, milli_of("0.33333333333333333333333333", CORELY_OK));
    TEST_ASSERT_EQUAL_INT64(1000000000000000000, milli_of("1000000000000000", CORELY_OK));
    (void)milli_of("99999999999999999999999", CORELY_E_TOO_LARGE);
    (void)milli_of("1e99", CORELY_E_TOO_LARGE);
    (void)milli_of("true", CORELY_E_INVALID);
    (void)milli_of("\"1\"", CORELY_E_INVALID);
}

static void assert_milli(const char *expected, int64_t thousandths)
{
    corely_json_writer_init(&writer, out, sizeof(out));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_json_milli(&writer, thousandths));
    assert_written(expected);
}

static void test_milli_writes_no_more_digits_than_it_needs(void)
{
    assert_milli("0", 0);
    assert_milli("2", 2000);
    assert_milli("200", 200000);
    assert_milli("1.5", 1500);
    assert_milli("-0.25", -250);
    assert_milli("0.001", 1);
    assert_milli("21.34", 21340);
    assert_milli("-9223372036854775.808", INT64_MIN);
}

static void test_utf8_length_measures_one_letter(void)
{
    TEST_ASSERT_EQUAL_size_t(1U, corely_json_utf8_length((const uint8_t *)"a", 1U));
    TEST_ASSERT_EQUAL_size_t(2U, corely_json_utf8_length((const uint8_t *)"\xc3\xa9", 2U));
    TEST_ASSERT_EQUAL_size_t(0U, corely_json_utf8_length((const uint8_t *)"\xc3\xa9", 1U));
    TEST_ASSERT_EQUAL_size_t(0U, corely_json_utf8_length((const uint8_t *)"\xff", 1U));
    TEST_ASSERT_EQUAL_size_t(0U, corely_json_utf8_length((const uint8_t *)"", 0U));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_validate_is_ok_for_every_kind_of_value);
    RUN_TEST(test_validate_is_invalid_for_text_that_is_not_json);
    RUN_TEST(test_validate_is_invalid_for_bad_text_inside_strings);
    RUN_TEST(test_validate_is_invalid_for_a_zero_byte);
    RUN_TEST(test_validate_is_too_large_for_nesting_past_the_limit);
    RUN_TEST(test_validate_is_too_large_for_text_past_the_limit);
    RUN_TEST(test_parse_is_too_large_for_more_tokens_than_the_pool);
    RUN_TEST(test_parse_is_invalid_for_no_pool_or_bad_text);
    RUN_TEST(test_type_names_each_value_for_a_mixed_array);
    RUN_TEST(test_size_and_skip_step_over_nested_values);
    RUN_TEST(test_member_walks_the_keys_in_order);
    RUN_TEST(test_find_matches_an_escaped_key_and_misses_a_prefix);
    RUN_TEST(test_item_reaches_each_entry_past_nested_ones);
    RUN_TEST(test_get_string_decodes_every_escape);
    RUN_TEST(test_get_string_is_too_large_or_invalid_when_it_cannot_fit);
    RUN_TEST(test_get_int64_reads_the_whole_range);
    RUN_TEST(test_get_bool_reads_true_and_false_only);
    RUN_TEST(test_writer_builds_nested_values_with_commas);
    RUN_TEST(test_writer_escapes_quotes_and_control_bytes);
    RUN_TEST(test_writer_output_reads_back_through_the_parser);
    RUN_TEST(test_writer_is_invalid_for_bad_utf8_or_no_text);
    RUN_TEST(test_writer_is_in_the_wrong_state_for_out_of_order_calls);
    RUN_TEST(test_writer_is_too_large_and_stays_failed_for_output_past_the_buffer);
    RUN_TEST(test_writer_is_too_large_for_nesting_past_the_limit);
    RUN_TEST(test_get_milli_reads_any_number_in_thousandths);
    RUN_TEST(test_milli_writes_no_more_digits_than_it_needs);
    RUN_TEST(test_utf8_length_measures_one_letter);
    return UNITY_END();
}
