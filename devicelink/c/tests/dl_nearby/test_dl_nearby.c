#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "conformance.h"
#include "corely/dl_nearby.h"
#include "unity.h"

static dl_nearby_pass_t given;
static dl_nearby_known_t known;

static dl_text_t text(const char *value)
{
    dl_text_t made = {value, strlen(value)};

    return made;
}

void setUp(void)
{
    given.mac = text(CASE_NEARBY_PASS_MAC);
    given.challenge = text(CASE_NEARBY_PASS_CHALLENGE);
    given.signature = text(CASE_NEARBY_PASS_SIGNATURE);
    given.has_expires = true;
    given.expires = CASE_NEARBY_PASS_EXPIRES;
    known.mac = text(CASE_NEARBY_PASS_MAC);
    known.challenge = text(CASE_NEARBY_PASS_CHALLENGE);
    known.key = text(CASE_NEARBY_PASS_PUBLIC_KEY);
    known.has_now = true;
    known.now = CASE_NEARBY_PASS_NOW;
}

void tearDown(void)
{
}

static void assert_refused(const char *error)
{
    dl_nearby_result_t result = dl_nearby_check(&given, &known);

    TEST_ASSERT_NOT_EQUAL(DL_NEARBY_OK, result);
    TEST_ASSERT_EQUAL_STRING(error, dl_nearby_error(result));
}

static void assert_taken(void)
{
    TEST_ASSERT_EQUAL(DL_NEARBY_OK, dl_nearby_check(&given, &known));
}

static void test_the_conformance_pass_is_taken(void)
{
    assert_taken();
    TEST_ASSERT_EQUAL_INT(CASE_NEARBY_PASS_LONGEST_S, DL_NEARBY_LONGEST_S);
}

static void test_a_mac_in_capitals_is_the_same_device(void)
{
    given.mac = text("28CDC1A700A7");
    known.mac = text("28CdC1a700A7");
    assert_taken();
}

static void test_every_conformance_refusal_has_its_error(void)
{
    given.mac = text(CASE_NEARBY_PASS_REFUSED_0_CHANGE_MAC);
    assert_refused(CASE_NEARBY_PASS_REFUSED_0_ERROR);
    setUp();
    given.challenge = text(CASE_NEARBY_PASS_REFUSED_1_CHANGE_CHALLENGE);
    assert_refused(CASE_NEARBY_PASS_REFUSED_1_ERROR);
    setUp();
    known.now = CASE_NEARBY_PASS_REFUSED_2_CHANGE_NOW;
    assert_refused(CASE_NEARBY_PASS_REFUSED_2_ERROR);
    known.now = CASE_NEARBY_PASS_REFUSED_3_CHANGE_NOW;
    assert_refused(CASE_NEARBY_PASS_REFUSED_3_ERROR);
    setUp();
    given.signature = text(CASE_NEARBY_PASS_REFUSED_4_CHANGE_SIGNATURE);
    assert_refused(CASE_NEARBY_PASS_REFUSED_4_ERROR);
    setUp();
    known.key.data = CASE_NEARBY_PASS_REFUSED_5_CHANGE_PUBLIC_KEY;
    assert_refused(CASE_NEARBY_PASS_REFUSED_5_ERROR);
    setUp();
    known.has_now = false;
    assert_refused(CASE_NEARBY_PASS_REFUSED_6_ERROR);
    TEST_ASSERT_EQUAL_UINT(7U, CASE_NEARBY_PASS_REFUSED_COUNT);
}

static void test_a_pass_without_a_whole_expiry_is_refused(void)
{
    given.has_expires = false;
    assert_refused("expires must be a whole number of seconds");
    TEST_ASSERT_EQUAL(DL_NEARBY_BAD_EXPIRES, dl_nearby_check(NULL, &known));
}

static void test_the_last_second_is_taken(void)
{
    known.now = given.expires;
    assert_taken();
    known.now = given.expires - DL_NEARBY_LONGEST_S;
    assert_taken();
}

static void test_a_spent_challenge_matches_nothing(void)
{
    known.challenge.length = 0U;
    given.challenge.length = 0U;
    assert_refused(CASE_NEARBY_PASS_REFUSED_1_ERROR);
}

static void test_an_expiry_at_either_end_is_refused(void)
{
    given.expires = INT64_MIN;
    assert_refused(CASE_NEARBY_PASS_REFUSED_2_ERROR);
    given.expires = INT64_MAX;
    assert_refused(CASE_NEARBY_PASS_REFUSED_3_ERROR);
}

static void test_a_clock_that_cannot_be_right_is_no_clock(void)
{
    known.now = -1;
    assert_refused(CASE_NEARBY_PASS_REFUSED_6_ERROR);
    known.now = UINT32_MAX;
    assert_refused(CASE_NEARBY_PASS_REFUSED_6_ERROR);
}

static void test_a_signature_or_key_that_is_not_one_is_refused(void)
{
    given.signature = text("not base64");
    assert_refused(CASE_NEARBY_PASS_REFUSED_4_ERROR);
    given.signature = text("AAAA");
    assert_refused(CASE_NEARBY_PASS_REFUSED_4_ERROR);
    given.signature.data = NULL;
    assert_refused(CASE_NEARBY_PASS_REFUSED_4_ERROR);
    setUp();
    known.key = text("AAAA");
    assert_refused(CASE_NEARBY_PASS_REFUSED_4_ERROR);
}

static void test_a_changed_expiry_is_not_signed(void)
{
    given.expires++;
    assert_refused(CASE_NEARBY_PASS_REFUSED_4_ERROR);
}

static void test_missing_parts_are_refused(void)
{
    TEST_ASSERT_EQUAL(DL_NEARBY_NO_KEY, dl_nearby_check(&given, NULL));
    known.key.length = 0U;
    TEST_ASSERT_EQUAL(DL_NEARBY_NO_KEY, dl_nearby_check(&given, &known));
    setUp();
    given.mac.data = NULL;
    TEST_ASSERT_EQUAL(DL_NEARBY_OTHER_DEVICE, dl_nearby_check(&given, &known));
    setUp();
    known.mac.length = 3U;
    TEST_ASSERT_EQUAL(DL_NEARBY_OTHER_DEVICE, dl_nearby_check(&given, &known));
}

static void test_every_result_has_its_own_error(void)
{
    TEST_ASSERT_EQUAL_STRING("", dl_nearby_error(DL_NEARBY_OK));
    for (int result = DL_NEARBY_NO_KEY; result < DL_NEARBY_RESULT_COUNT; result++)
    {
        TEST_ASSERT_GREATER_THAN_size_t(0U, strlen(dl_nearby_error((dl_nearby_result_t)result)));
    }
    TEST_ASSERT_EQUAL_STRING(CASE_NEARBY_PASS_REFUSED_4_ERROR,
                             dl_nearby_error(DL_NEARBY_RESULT_COUNT));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_the_conformance_pass_is_taken);
    RUN_TEST(test_a_mac_in_capitals_is_the_same_device);
    RUN_TEST(test_every_conformance_refusal_has_its_error);
    RUN_TEST(test_a_pass_without_a_whole_expiry_is_refused);
    RUN_TEST(test_the_last_second_is_taken);
    RUN_TEST(test_a_spent_challenge_matches_nothing);
    RUN_TEST(test_an_expiry_at_either_end_is_refused);
    RUN_TEST(test_a_clock_that_cannot_be_right_is_no_clock);
    RUN_TEST(test_a_signature_or_key_that_is_not_one_is_refused);
    RUN_TEST(test_a_changed_expiry_is_not_signed);
    RUN_TEST(test_missing_parts_are_refused);
    RUN_TEST(test_every_result_has_its_own_error);
    return UNITY_END();
}
