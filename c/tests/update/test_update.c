#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "corely/sign.h"
#include "corely/status.h"
#include "corely/update.h"
#include "unity.h"

#define IMAGE_BYTES 1000U
#define TEXT_MAX 512U

static const char signed_manifest[] =
    "{\"version\":\"1.4.2+c3\",\"files\":[{\"path\":\"bellwether-c3.bin\",\"size\":1000,"
    "\"sha256\":\"1e9bc38cbf860b9ec31918b065f9b52476c549a782e0e7990bed8ce3868d2371\"}],"
    "\"signature\":\"ce09a377cf545562f2f4e18a497af85f1b7e180cc905b5e6f192745407a05900"
    "f3ffd5ea926b021c551c37897c8c4cf62ee3ac5061d2caeadcf6124028708901\"}";

static const uint8_t release_key[CORELY_SIGN_PUBLIC_BYTES] = {
    0x03U, 0xa1U, 0x07U, 0xbfU, 0xf3U, 0xceU, 0x10U, 0xbeU, 0x1dU, 0x70U, 0xddU,
    0x18U, 0xe7U, 0x4bU, 0xc0U, 0x99U, 0x67U, 0xe4U, 0xd6U, 0x30U, 0x9bU, 0xa5U,
    0x0dU, 0x5fU, 0x1dU, 0xdcU, 0x86U, 0x64U, 0x12U, 0x55U, 0x31U, 0xb8U};

static uint8_t image[IMAGE_BYTES];
static char text[TEXT_MAX];
static corely_release_t release;

static corely_status_t parse_edited(const char *from, const char *to)
{
    const char *at = strstr(signed_manifest, from);
    size_t before = (size_t)(at - signed_manifest);
    size_t from_length = strlen(from);
    size_t to_length = strlen(to);
    size_t after = strlen(signed_manifest) - before - from_length;

    TEST_ASSERT_NOT_NULL(at);
    memcpy(text, signed_manifest, before);
    memcpy(&text[before], to, to_length);
    memcpy(&text[before + to_length], &signed_manifest[before + from_length], after);
    return corely_release_parse(&release, text, before + to_length + after, release_key);
}

static corely_status_t parse_text(const char *manifest)
{
    return corely_release_parse(&release, manifest, strlen(manifest), release_key);
}

static corely_status_t check_image(const uint8_t *data, size_t length, size_t chunk)
{
    corely_image_check_t check;
    corely_status_t status = corely_image_start(&check, &release);

    for (size_t done = 0U; (done < length) && (status == CORELY_OK); done += chunk)
    {
        size_t take = ((length - done) < chunk) ? (length - done) : chunk;
        status = corely_image_write(&check, &data[done], take);
    }
    return (status == CORELY_OK) ? corely_image_finish(&check) : status;
}

void setUp(void)
{
    for (uint32_t i = 0U; i < IMAGE_BYTES; i++)
    {
        image[i] = (uint8_t)(((i * 7U) + 3U) & 0xFFU);
    }
    memset(&release, 0, sizeof(release));
}

void tearDown(void)
{
}

static void test_release_parse_reads_a_manifest_the_release_tooling_signed(void)
{
    TEST_ASSERT_EQUAL(CORELY_OK, parse_text(signed_manifest));

    TEST_ASSERT_EQUAL_STRING("1.4.2+c3", release.version);
    TEST_ASSERT_EQUAL_STRING("bellwether-c3.bin", release.path);
    TEST_ASSERT_EQUAL_UINT32(IMAGE_BYTES, release.size);
    TEST_ASSERT_EQUAL_HEX8(0x1eU, release.sha256[0]);
    TEST_ASSERT_EQUAL_HEX8(0x71U, release.sha256[31]);
}

static void test_release_parse_refuses_any_change_to_what_was_signed(void)
{
    uint8_t other_key[CORELY_SIGN_PUBLIC_BYTES];

    TEST_ASSERT_EQUAL(CORELY_E_AUTH, parse_edited("\"size\":1000", "\"size\":999"));
    TEST_ASSERT_EQUAL(CORELY_E_AUTH, parse_edited("1.4.2+c3", "1.4.3+c3"));
    TEST_ASSERT_EQUAL(CORELY_E_AUTH, parse_edited("bellwether-c3.bin", "bellwether-c4.bin"));
    TEST_ASSERT_EQUAL(CORELY_E_AUTH, parse_edited("1e9bc3", "0e9bc3"));
    TEST_ASSERT_EQUAL(CORELY_E_AUTH, parse_edited("ce09a3", "de09a3"));
    TEST_ASSERT_EQUAL_STRING("", release.version);

    memcpy(other_key, release_key, sizeof(other_key));
    other_key[0] ^= 0x01U;
    TEST_ASSERT_NOT_EQUAL(CORELY_OK, corely_release_parse(&release, signed_manifest,
                                                          strlen(signed_manifest), other_key));
}

static void test_release_parse_refuses_a_missing_or_malformed_signature(void)
{
    TEST_ASSERT_EQUAL(CORELY_E_AUTH,
                      parse_edited(",\"signature\":\"ce09", ",\"signaturx\":\"ce09"));
    TEST_ASSERT_EQUAL(CORELY_E_AUTH, parse_edited("ce09a3", "ce09"));
    TEST_ASSERT_EQUAL(CORELY_E_AUTH, parse_edited("ce09a3", "zz09a3"));
    TEST_ASSERT_EQUAL(CORELY_E_AUTH,
                      parse_edited("\"signature\":\"ce09a3", "\"signature\":7,\"x\":\"ce09a3"));
    TEST_ASSERT_EQUAL(CORELY_OK, parse_edited("ce09a377", "CE09A377"));
}

static void test_release_parse_refuses_a_manifest_of_the_wrong_shape(void)
{
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, parse_edited("bellwether-c3.bin", "../c3.bin"));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, parse_edited("bellwether-c3.bin", "/c3.bin"));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, parse_edited("bellwether-c3.bin", "a/../c3.bin"));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, parse_edited("bellwether-c3.bin", "bell wether.bin"));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, parse_edited("bellwether-c3.bin", "bell\\u0085.bin"));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, parse_edited("1.4.2+c3", "1.4.2 c3"));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, parse_edited("1.4.2+c3", ""));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, parse_edited("\"size\":1000", "\"size\":0"));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, parse_edited("\"size\":1000", "\"size\":-1"));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, parse_edited("\"size\":1000", "\"size\":4294967296"));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, parse_edited("1e9bc3", "1E9BC3"));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, parse_edited("1e9bc3", "1e9b"));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, parse_edited("\"version\"", "\"versions\""));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID,
                      parse_edited("\"files\":[{", "\"files\":[{\"path\":\"b\"},{"));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, parse_text("{\"version\":\"1.0.0\",\"files\":[]}"));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, parse_text("{\"version\":\"1.0.0\",\"files\":{}}"));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, parse_text("{\"version\":\"1.0.0\",\"files\":[7]}"));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, parse_text("[1]"));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, parse_text("{\"version\":"));
    TEST_ASSERT_EQUAL(CORELY_E_TOO_LARGE,
                      parse_edited("1.4.2+c3", "1.4.2+0123456789012345678901234567890123"));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_release_parse(NULL, "{}", 2U, release_key));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_release_parse(&release, NULL, 2U, release_key));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_release_parse(&release, "{}", 2U, NULL));
}

static void test_version_parse_takes_three_numbers_and_ignores_build_text(void)
{
    corely_version_t version = {0U, 0U, 0U};

    TEST_ASSERT_EQUAL(CORELY_OK, corely_version_parse("1.4.2+c3.debug", &version));
    TEST_ASSERT_EQUAL_UINT32(1U, version.major);
    TEST_ASSERT_EQUAL_UINT32(4U, version.minor);
    TEST_ASSERT_EQUAL_UINT32(2U, version.patch);
    TEST_ASSERT_EQUAL(CORELY_OK, corely_version_parse("999999999.0.10", &version));
    TEST_ASSERT_EQUAL_UINT32(999999999U, version.major);

    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_version_parse("1.4", &version));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_version_parse("1.4.2.1", &version));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_version_parse("1.2+3.4", &version));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_version_parse("1000000000.0.0", &version));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_version_parse("a.b.c", &version));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_version_parse("", &version));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_version_parse(NULL, &version));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_version_parse("1.2.3", NULL));
}

static void test_release_newer_compares_numbers_not_text(void)
{
    TEST_ASSERT_EQUAL(CORELY_OK, parse_text(signed_manifest));

    TEST_ASSERT_TRUE(corely_release_newer(&release, "1.4.1"));
    TEST_ASSERT_TRUE(corely_release_newer(&release, "0.9.99+old"));
    TEST_ASSERT_TRUE(corely_release_newer(&release, "not a version"));
    TEST_ASSERT_FALSE(corely_release_newer(&release, "1.4.2"));
    TEST_ASSERT_FALSE(corely_release_newer(&release, "1.10.0"));
    TEST_ASSERT_FALSE(corely_release_newer(&release, "2.0.0"));
    TEST_ASSERT_FALSE(corely_release_newer(NULL, "1.0.0"));

    strcpy(release.version, "unversioned");
    TEST_ASSERT_FALSE(corely_release_newer(&release, "0.0.0"));
}

static void test_image_check_passes_the_signed_image_in_any_chunks(void)
{
    TEST_ASSERT_EQUAL(CORELY_OK, parse_text(signed_manifest));

    TEST_ASSERT_EQUAL(CORELY_OK, check_image(image, IMAGE_BYTES, 1U));
    TEST_ASSERT_EQUAL(CORELY_OK, check_image(image, IMAGE_BYTES, 333U));
    TEST_ASSERT_EQUAL(CORELY_OK, check_image(image, IMAGE_BYTES, IMAGE_BYTES));
}

static void test_image_check_refuses_a_changed_short_or_long_image(void)
{
    corely_image_check_t check;

    TEST_ASSERT_EQUAL(CORELY_OK, parse_text(signed_manifest));
    image[500] ^= 0x01U;
    TEST_ASSERT_EQUAL(CORELY_E_AUTH, check_image(image, IMAGE_BYTES, 64U));
    image[500] ^= 0x01U;
    TEST_ASSERT_EQUAL(CORELY_E_AUTH, check_image(image, IMAGE_BYTES - 1U, 64U));

    TEST_ASSERT_EQUAL(CORELY_OK, corely_image_start(&check, &release));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_image_write(&check, image, IMAGE_BYTES));
    TEST_ASSERT_EQUAL(CORELY_E_TOO_LARGE, corely_image_write(&check, image, 1U));
    TEST_ASSERT_EQUAL(CORELY_E_TOO_LARGE, corely_image_write(&check, image, 0U));
    TEST_ASSERT_EQUAL(CORELY_E_TOO_LARGE, corely_image_finish(&check));
}

static void test_image_check_finishes_once_and_refuses_bad_arguments(void)
{
    corely_image_check_t check;
    corely_release_t empty;

    TEST_ASSERT_EQUAL(CORELY_OK, parse_text(signed_manifest));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_image_start(&check, &release));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_image_write(&check, image, IMAGE_BYTES));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_image_finish(&check));
    TEST_ASSERT_EQUAL(CORELY_E_STATE, corely_image_finish(&check));
    TEST_ASSERT_EQUAL(CORELY_E_STATE, corely_image_write(&check, image, 1U));

    memset(&empty, 0, sizeof(empty));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_image_start(&check, &empty));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_image_start(NULL, &release));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_image_start(&check, NULL));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_image_write(NULL, image, 1U));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_image_write(&check, NULL, 1U));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_image_finish(NULL));
}

static void test_a_release_never_tried_is_allowed(void)
{
    const corely_trials_t trials = {0};

    TEST_ASSERT_TRUE(corely_trials_allow(&trials, "1.0.0", 0));
    TEST_ASSERT_TRUE(corely_trials_allow(&trials, "", 0));
}

static void test_a_failed_release_waits_a_day_then_three_then_for_another(void)
{
    const int64_t day = 86400;
    corely_trials_t trials = {0};

    TEST_ASSERT_EQUAL(CORELY_OK, corely_trials_fail(&trials, "1.0.0", 1000));
    TEST_ASSERT_FALSE(corely_trials_allow(&trials, "1.0.0", 999 + day));
    TEST_ASSERT_TRUE(corely_trials_allow(&trials, "1.0.0", 1000 + day));
    TEST_ASSERT_TRUE(corely_trials_allow(&trials, "1.0.1", 1000));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_trials_fail(&trials, "1.0.0", 2000));
    TEST_ASSERT_FALSE(corely_trials_allow(&trials, "1.0.0", 1999 + (3 * day)));
    TEST_ASSERT_TRUE(corely_trials_allow(&trials, "1.0.0", 2000 + (3 * day)));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_trials_fail(&trials, "1.0.0", 3000));
    TEST_ASSERT_FALSE(corely_trials_allow(&trials, "1.0.0", 3000 + (1000 * day)));
    TEST_ASSERT_TRUE(corely_trials_allow(&trials, "1.0.0+b", 3000));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_trials_fail(&trials, "1.0.0", 4000));
    TEST_ASSERT_EQUAL_UINT8(CORELY_TRIALS_MAX, trials.failed);
    TEST_ASSERT_EQUAL(CORELY_OK, corely_trials_fail(&trials, "1.0.1", 5000));
    TEST_ASSERT_EQUAL_UINT8(1U, trials.failed);
    TEST_ASSERT_TRUE(corely_trials_allow(&trials, "1.0.0", 5000));
}

static void test_a_failure_dated_ahead_of_the_clock_waits_no_longer_than_any_other(void)
{
    const int64_t day = 86400;
    corely_trials_t trials = {0};

    TEST_ASSERT_EQUAL(CORELY_OK, corely_trials_fail(&trials, "1.0.0", 1000));
    TEST_ASSERT_FALSE(corely_trials_allow(&trials, "1.0.0", 999));
    TEST_ASSERT_FALSE(corely_trials_allow(&trials, "1.0.0", 1001 - day));
    TEST_ASSERT_TRUE(corely_trials_allow(&trials, "1.0.0", 1000 - day));
}

static void test_trials_refuse_what_they_cannot_hold(void)
{
    corely_trials_t trials = {0};
    const char *too_long = "1.2.3+0123456789012345678901234567";

    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_trials_fail(NULL, "1.0.0", 0));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_trials_fail(&trials, NULL, 0));
    TEST_ASSERT_EQUAL(CORELY_E_TOO_LARGE, corely_trials_fail(&trials, too_long, 0));
    TEST_ASSERT_FALSE(corely_trials_allow(NULL, "1.0.0", 0));
    TEST_ASSERT_FALSE(corely_trials_allow(&trials, NULL, 0));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_release_parse_reads_a_manifest_the_release_tooling_signed);
    RUN_TEST(test_release_parse_refuses_any_change_to_what_was_signed);
    RUN_TEST(test_release_parse_refuses_a_missing_or_malformed_signature);
    RUN_TEST(test_release_parse_refuses_a_manifest_of_the_wrong_shape);
    RUN_TEST(test_version_parse_takes_three_numbers_and_ignores_build_text);
    RUN_TEST(test_release_newer_compares_numbers_not_text);
    RUN_TEST(test_image_check_passes_the_signed_image_in_any_chunks);
    RUN_TEST(test_image_check_refuses_a_changed_short_or_long_image);
    RUN_TEST(test_image_check_finishes_once_and_refuses_bad_arguments);
    RUN_TEST(test_a_release_never_tried_is_allowed);
    RUN_TEST(test_a_failed_release_waits_a_day_then_three_then_for_another);
    RUN_TEST(test_a_failure_dated_ahead_of_the_clock_waits_no_longer_than_any_other);
    RUN_TEST(test_trials_refuse_what_they_cannot_hold);
    return UNITY_END();
}
