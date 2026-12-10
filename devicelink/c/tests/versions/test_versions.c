#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "conformance.h"
#include "corely/status.h"
#include "corely/update.h"
#include "unity.h"

typedef struct
{
    const char *text;
    uint32_t numbers[3];
} number_case_t;

typedef struct
{
    const char *left;
    const char *right;
    int order;
} comparison_case_t;

#define NUMBER(i)                                                                                  \
    {CASE_VERSIONS_NUMBERS_##i##_0,                                                                \
     {CASE_VERSIONS_NUMBERS_##i##_1_0, CASE_VERSIONS_NUMBERS_##i##_1_1,                            \
      CASE_VERSIONS_NUMBERS_##i##_1_2}},
#define COMPARISON(i)                                                                              \
    {CASE_VERSIONS_COMPARISONS_##i##_0, CASE_VERSIONS_COMPARISONS_##i##_1,                         \
     CASE_VERSIONS_COMPARISONS_##i##_2},

static const number_case_t numbers[] = {CASE_VERSIONS_NUMBERS_EACH(NUMBER)};
static const comparison_case_t comparisons[] = {CASE_VERSIONS_COMPARISONS_EACH(COMPARISON)};

void setUp(void)
{
}

void tearDown(void)
{
}

static bool is_newer(const char *candidate, const char *current)
{
    corely_release_t release = {0};

    if (candidate != NULL)
    {
        TEST_ASSERT_LESS_THAN_size_t(sizeof(release.version), strlen(candidate));
        memcpy(release.version, candidate, strlen(candidate));
    }
    return corely_release_newer(&release, current);
}

static void test_every_conformance_number_reads_the_same(void)
{
    for (size_t i = 0U; i < (sizeof(numbers) / sizeof(numbers[0])); i++)
    {
        const uint32_t *expected = numbers[i].numbers;
        corely_version_t version = {0U, 0U, 0U};
        bool reads = (expected[0] + expected[1] + expected[2]) > 0U;

        TEST_ASSERT_EQUAL_MESSAGE(reads ? CORELY_OK : CORELY_E_INVALID,
                                  corely_version_parse(numbers[i].text, &version), numbers[i].text);
        TEST_ASSERT_EQUAL_UINT32(expected[0], version.major);
        TEST_ASSERT_EQUAL_UINT32(expected[1], version.minor);
        TEST_ASSERT_EQUAL_UINT32(expected[2], version.patch);
    }
}

static void test_every_conformance_comparison_comes_out_the_same(void)
{
    for (size_t i = 0U; i < (sizeof(comparisons) / sizeof(comparisons[0])); i++)
    {
        const comparison_case_t *pair = &comparisons[i];

        TEST_ASSERT_EQUAL_MESSAGE(pair->order > 0, is_newer(pair->left, pair->right), pair->left);
        TEST_ASSERT_EQUAL_MESSAGE(pair->order < 0, is_newer(pair->right, pair->left), pair->left);
    }
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_every_conformance_number_reads_the_same);
    RUN_TEST(test_every_conformance_comparison_comes_out_the_same);
    return UNITY_END();
}
