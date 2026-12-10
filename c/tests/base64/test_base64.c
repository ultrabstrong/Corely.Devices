#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "corely/base64.h"
#include "corely/status.h"
#include "unity.h"

static const char *const encoded[] = {"",         "Zg==",     "Zm8=",    "Zm9v",
                                      "Zm9vYg==", "Zm9vYmE=", "Zm9vYmFy"};

void setUp(void)
{
}

void tearDown(void)
{
}

static void test_encode_matches_rfc_4648(void)
{
    char out[16];
    size_t written = 0U;

    for (size_t i = 1U; i < 7U; i++)
    {
        TEST_ASSERT_EQUAL(CORELY_OK, corely_base64_encode(out, sizeof(out),
                                                          (const uint8_t *)"foobar", i, &written));
        TEST_ASSERT_EQUAL_size_t(strlen(encoded[i]), written);
        TEST_ASSERT_EQUAL_MEMORY(encoded[i], out, written);
    }
}

static void test_decode_matches_rfc_4648(void)
{
    uint8_t out[16];
    size_t written = 0U;

    for (size_t i = 1U; i < 7U; i++)
    {
        TEST_ASSERT_EQUAL(CORELY_OK, corely_base64_decode(out, sizeof(out), encoded[i],
                                                          strlen(encoded[i]), &written));
        TEST_ASSERT_EQUAL_size_t(i, written);
        TEST_ASSERT_EQUAL_MEMORY("foobar", out, written);
    }
}

static void test_empty_input_is_empty_output(void)
{
    char text[4];
    uint8_t data[4];
    size_t written = 99U;

    TEST_ASSERT_EQUAL(CORELY_OK, corely_base64_encode(text, sizeof(text), NULL, 0U, &written));
    TEST_ASSERT_EQUAL_size_t(0U, written);
    written = 99U;
    TEST_ASSERT_EQUAL(CORELY_OK, corely_base64_decode(data, sizeof(data), NULL, 0U, &written));
    TEST_ASSERT_EQUAL_size_t(0U, written);
}

static void test_every_byte_round_trips(void)
{
    uint8_t data[256];
    uint8_t back[256];
    char text[CORELY_BASE64_LENGTH(256U)];
    size_t written = 0U;
    size_t read = 0U;

    for (size_t i = 0U; i < sizeof(data); i++)
    {
        data[i] = (uint8_t)(255U - i);
    }
    TEST_ASSERT_EQUAL(CORELY_OK,
                      corely_base64_encode(text, sizeof(text), data, sizeof(data), &written));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_base64_decode(back, sizeof(back), text, written, &read));
    TEST_ASSERT_EQUAL_size_t(sizeof(data), read);
    TEST_ASSERT_EQUAL_MEMORY(data, back, sizeof(data));
}

static void test_decode_refuses_anything_not_canonical(void)
{
    static const char *const refused[] = {"Zg",   "Zg=",  "Z===", "Zh==", "Zm9=",     "Zm9v!A==",
                                          "Zm-v", "Zm_v", "=Zg=", "Zg=a", "Zm9vYg== "};
    uint8_t out[16];
    size_t written = 0U;

    for (size_t i = 0U; i < (sizeof(refused) / sizeof(refused[0])); i++)
    {
        TEST_ASSERT_EQUAL_MESSAGE(
            CORELY_E_INVALID,
            corely_base64_decode(out, sizeof(out), refused[i], strlen(refused[i]), &written),
            refused[i]);
    }
}

static void test_too_small_an_output_and_bad_arguments_are_refused(void)
{
    uint8_t out[2];
    char text[7];
    size_t written = 0U;

    TEST_ASSERT_EQUAL(CORELY_E_TOO_LARGE,
                      corely_base64_decode(out, sizeof(out), "Zm9v", 4U, &written));
    TEST_ASSERT_EQUAL(
        CORELY_E_TOO_LARGE,
        corely_base64_encode(text, sizeof(text), (const uint8_t *)"foob", 4U, &written));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_base64_encode(NULL, 8U, out, 1U, &written));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_base64_encode(text, 8U, NULL, 1U, &written));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_base64_encode(text, 8U, out, 1U, NULL));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_base64_decode(NULL, 8U, "Zm9v", 4U, &written));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_base64_decode(out, 8U, NULL, 4U, &written));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_base64_decode(out, 8U, "Zm9v", 4U, NULL));
    TEST_ASSERT_EQUAL(CORELY_E_TOO_LARGE,
                      corely_base64_encode(text, SIZE_MAX, out, SIZE_MAX, &written));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_encode_matches_rfc_4648);
    RUN_TEST(test_decode_matches_rfc_4648);
    RUN_TEST(test_empty_input_is_empty_output);
    RUN_TEST(test_every_byte_round_trips);
    RUN_TEST(test_decode_refuses_anything_not_canonical);
    RUN_TEST(test_too_small_an_output_and_bad_arguments_are_refused);
    return UNITY_END();
}
