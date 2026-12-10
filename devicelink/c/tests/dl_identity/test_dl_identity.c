#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "conformance.h"
#include "corely/base64.h"
#include "corely/dl_identity.h"
#include "corely/sign.h"
#include "corely/status.h"
#include "unity.h"

static uint8_t seed[CORELY_SIGN_SEED_BYTES];
static uint8_t digest[CORELY_SHA256_BYTES];
static char signature[DL_IDENTITY_SIGNATURE_LENGTH + 1U];
static dl_identity_t identity;

void setUp(void)
{
    size_t written = 0U;

    TEST_ASSERT_EQUAL(CORELY_OK,
                      corely_base64_decode(seed, sizeof(seed), CASE_SIGNED_REQUESTS_0_SEED,
                                           strlen(CASE_SIGNED_REQUESTS_0_SEED), &written));
    TEST_ASSERT_EQUAL(CORELY_OK, dl_identity_init(&identity, seed));
}

void tearDown(void)
{
}

static void test_init_derives_the_conformance_public_key(void)
{
    TEST_ASSERT_EQUAL_STRING(CASE_SIGNED_REQUESTS_0_PUBLIC_KEY, identity.public_key);
    TEST_ASSERT_EQUAL_STRING(CASE_SETUP_0_ANSWER_ALGORITHM, DL_IDENTITY_ALGORITHM);
}

static void test_sign_makes_the_conformance_signature(void)
{
    TEST_ASSERT_EQUAL(CORELY_OK,
                      corely_sign_sha256(digest, (const uint8_t *)CASE_SIGNED_REQUESTS_0_MESSAGE,
                                         strlen(CASE_SIGNED_REQUESTS_0_MESSAGE)));
    TEST_ASSERT_EQUAL(CORELY_OK, dl_identity_sign(&identity, digest, signature));
    TEST_ASSERT_EQUAL_STRING(CASE_SIGNED_REQUESTS_0_SIGNATURE, signature);
}

static void test_bad_arguments_are_refused(void)
{
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, dl_identity_init(NULL, seed));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, dl_identity_init(&identity, NULL));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, dl_identity_sign(NULL, digest, signature));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, dl_identity_sign(&identity, NULL, signature));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, dl_identity_sign(&identity, digest, NULL));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_init_derives_the_conformance_public_key);
    RUN_TEST(test_sign_makes_the_conformance_signature);
    RUN_TEST(test_bad_arguments_are_refused);
    return UNITY_END();
}
