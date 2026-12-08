#include <stdint.h>
#include <string.h>

#include "corely/port/sha256.h"
#include "corely/sign.h"
#include "unity.h"
#include "vectors.h"

#define VECTORS (sizeof(sign_vectors) / sizeof(sign_vectors[0]))

static uint8_t signature[CORELY_SIGN_BYTES];
static uint8_t public_key[CORELY_SIGN_PUBLIC_BYTES];
static uint8_t digest[CORELY_SHA256_BYTES];

void setUp(void)
{
    memset(signature, 0, sizeof(signature));
    memset(public_key, 0, sizeof(public_key));
    memset(digest, 0, sizeof(digest));
}

void tearDown(void)
{
}

static void test_sign_public_key_matches_rfc_8032_for_each_seed(void)
{
    for (size_t i = 0U; i < VECTORS; i++)
    {
        const sign_vector_t *vector = &sign_vectors[i];

        TEST_ASSERT_EQUAL(CORELY_OK, corely_sign_public_key(public_key, vector->seed));
        TEST_ASSERT_EQUAL_MEMORY_MESSAGE(vector->public_key, public_key, sizeof(public_key),
                                         vector->name);
    }
}

static void test_sign_public_key_leaves_the_seed_as_it_was(void)
{
    uint8_t seed[CORELY_SIGN_SEED_BYTES];

    memcpy(seed, sign_vectors[0].seed, sizeof(seed));

    TEST_ASSERT_EQUAL(CORELY_OK, corely_sign_public_key(public_key, seed));
    TEST_ASSERT_EQUAL_MEMORY(sign_vectors[0].seed, seed, sizeof(seed));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_sign_message(signature, seed, NULL, 0U));
    TEST_ASSERT_EQUAL_MEMORY(sign_vectors[0].seed, seed, sizeof(seed));
}

static void test_sign_message_matches_rfc_8032_for_each_message(void)
{
    for (size_t i = 0U; i < VECTORS; i++)
    {
        const sign_vector_t *vector = &sign_vectors[i];
        const uint8_t *message = (vector->length == 0U) ? NULL : vector->message;

        TEST_ASSERT_EQUAL(CORELY_OK,
                          corely_sign_message(signature, vector->seed, message, vector->length));
        TEST_ASSERT_EQUAL_MEMORY_MESSAGE(vector->signature, signature, sizeof(signature),
                                         vector->name);
    }
}

static void test_sign_verify_is_ok_for_each_rfc_8032_signature(void)
{
    for (size_t i = 0U; i < VECTORS; i++)
    {
        const sign_vector_t *vector = &sign_vectors[i];

        TEST_ASSERT_EQUAL_MESSAGE(CORELY_OK,
                                  corely_sign_verify(vector->signature, vector->public_key,
                                                     vector->message, vector->length),
                                  vector->name);
    }
}

static void test_sign_verify_is_auth_for_a_changed_message_signature_or_key(void)
{
    const sign_vector_t *vector = &sign_vectors[2];
    uint8_t changed[CORELY_SIGN_BYTES];
    uint8_t message[2];

    memcpy(message, vector->message, sizeof(message));
    message[1] ^= 0x01U;
    TEST_ASSERT_EQUAL(CORELY_E_AUTH,
                      corely_sign_verify(vector->signature, vector->public_key, message, 2U));

    memcpy(changed, vector->signature, sizeof(changed));
    changed[0] ^= 0x01U;
    TEST_ASSERT_EQUAL(CORELY_E_AUTH, corely_sign_verify(changed, vector->public_key,
                                                        vector->message, vector->length));

    TEST_ASSERT_EQUAL(CORELY_E_AUTH,
                      corely_sign_verify(vector->signature, sign_vectors[1].public_key,
                                         vector->message, vector->length));
}

static void test_sign_verify_is_auth_for_a_signature_whose_s_is_not_reduced(void)
{
    const sign_vector_t *vector = &sign_vectors[0];
    uint8_t changed[CORELY_SIGN_BYTES];
    uint16_t carry = 0U;
    static const uint8_t order[32] = {0xED, 0xD3, 0xF5, 0x5C, 0x1A, 0x63, 0x12, 0x58,
                                      0xD6, 0x9C, 0xF7, 0xA2, 0xDE, 0xF9, 0xDE, 0x14,
                                      0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
                                      0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x10};

    memcpy(changed, vector->signature, sizeof(changed));
    for (size_t i = 0U; i < 32U; i++)
    {
        carry = (uint16_t)(carry + changed[32U + i] + order[i]);
        changed[32U + i] = (uint8_t)carry;
        carry = (uint16_t)(carry >> 8U);
    }

    TEST_ASSERT_EQUAL(CORELY_E_AUTH, corely_sign_verify(changed, vector->public_key, NULL, 0U));
}

static void test_sign_functions_are_invalid_for_missing_arguments(void)
{
    const sign_vector_t *vector = &sign_vectors[0];

    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_sign_public_key(NULL, vector->seed));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_sign_public_key(public_key, NULL));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_sign_message(NULL, vector->seed, NULL, 0U));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_sign_message(signature, NULL, NULL, 0U));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_sign_message(signature, vector->seed, NULL, 1U));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_sign_verify(NULL, vector->public_key, NULL, 0U));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_sign_verify(signature, NULL, NULL, 0U));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_sign_verify(signature, public_key, NULL, 1U));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_sign_sha256(digest, NULL, 1U));
}

static void test_sign_sha256_matches_fips_180_for_short_messages(void)
{
    const char *two_blocks = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";

    TEST_ASSERT_EQUAL(CORELY_OK, corely_sign_sha256(digest, NULL, 0U));
    TEST_ASSERT_EQUAL_MEMORY(sha256_empty, digest, sizeof(digest));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_sign_sha256(digest, (const uint8_t *)"abc", 3U));
    TEST_ASSERT_EQUAL_MEMORY(sha256_abc, digest, sizeof(digest));
    TEST_ASSERT_EQUAL(CORELY_OK,
                      corely_sign_sha256(digest, (const uint8_t *)two_blocks, strlen(two_blocks)));
    TEST_ASSERT_EQUAL_MEMORY(sha256_two_blocks, digest, sizeof(digest));
}

static void test_sha256_streams_a_million_bytes_in_uneven_pieces(void)
{
    corely_sha256_t context;
    uint8_t piece[997];
    size_t left = 1000000U;

    memset(piece, 'a', sizeof(piece));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_sha256_start(&context));
    while (left > 0U)
    {
        size_t size = (left < sizeof(piece)) ? left : sizeof(piece);
        TEST_ASSERT_EQUAL(CORELY_OK, corely_sha256_update(&context, piece, size));
        left -= size;
    }
    TEST_ASSERT_EQUAL(CORELY_OK, corely_sha256_finish(&context, digest));

    TEST_ASSERT_EQUAL_MEMORY(sha256_million_a, digest, sizeof(digest));
}

static void test_sha256_is_invalid_for_missing_arguments(void)
{
    corely_sha256_t context;

    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_sha256_start(NULL));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_sha256_start(&context));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_sha256_update(NULL, (const uint8_t *)"a", 1U));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_sha256_update(&context, NULL, 1U));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_sha256_finish(NULL, digest));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_sha256_finish(&context, NULL));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_sign_public_key_matches_rfc_8032_for_each_seed);
    RUN_TEST(test_sign_public_key_leaves_the_seed_as_it_was);
    RUN_TEST(test_sign_message_matches_rfc_8032_for_each_message);
    RUN_TEST(test_sign_verify_is_ok_for_each_rfc_8032_signature);
    RUN_TEST(test_sign_verify_is_auth_for_a_changed_message_signature_or_key);
    RUN_TEST(test_sign_verify_is_auth_for_a_signature_whose_s_is_not_reduced);
    RUN_TEST(test_sign_functions_are_invalid_for_missing_arguments);
    RUN_TEST(test_sign_sha256_matches_fips_180_for_short_messages);
    RUN_TEST(test_sha256_streams_a_million_bytes_in_uneven_pieces);
    RUN_TEST(test_sha256_is_invalid_for_missing_arguments);
    return UNITY_END();
}
