#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "corely/gas_index.h"
#include "corely/status.h"
#include "gas_vectors.h"
#include "unity.h"

#define VECTORS (sizeof(gas_vectors) / sizeof(gas_vectors[0]))
#define STEADY_RAW 1337U
#define STEADY_SAMPLES 201U
#define DAY_SAMPLES 86400U

static corely_gas_index_t gas;

void setUp(void)
{
}

void tearDown(void)
{
}

static int32_t distance(int32_t a, int32_t b)
{
    return (a > b) ? (a - b) : (b - a);
}

static void test_gas_index_voc_matches_sensirions_vectors_within_one(void)
{
    int32_t index = -1;

    TEST_ASSERT_EQUAL(CORELY_OK, corely_gas_index_init(&gas, CORELY_GAS_VOC));
    for (size_t i = 0U; i < VECTORS; i++)
    {
        const gas_vector_t *vector = &gas_vectors[i];
        bool known = corely_gas_index_process(&gas, vector->raw, &index);

        TEST_ASSERT_EQUAL(vector->known, known);
        if (known)
        {
            TEST_ASSERT_LESS_OR_EQUAL_INT32(1, distance(vector->rust_index, index));
            TEST_ASSERT_LESS_OR_EQUAL_INT32(1, distance(vector->python_index, index));
        }
        else
        {
            TEST_ASSERT_EQUAL_INT32(0, index);
        }
    }
}

static int32_t steady(corely_gas_kind_t kind, uint32_t samples)
{
    int32_t index = 0;

    TEST_ASSERT_EQUAL(CORELY_OK, corely_gas_index_init(&gas, kind));
    for (uint32_t i = 0U; i < samples; i++)
    {
        (void)corely_gas_index_process(&gas, STEADY_RAW, &index);
    }
    return index;
}

static void test_gas_index_settles_where_sensirion_says_for_a_steady_signal(void)
{
    TEST_ASSERT_EQUAL_INT32(100, steady(CORELY_GAS_VOC, STEADY_SAMPLES));
    TEST_ASSERT_EQUAL_INT32(1, steady(CORELY_GAS_NOX, STEADY_SAMPLES));
}

static void test_gas_index_holds_through_a_day_of_a_steady_signal(void)
{
    TEST_ASSERT_EQUAL_INT32(100, steady(CORELY_GAS_VOC, DAY_SAMPLES));
    TEST_ASSERT_EQUAL_INT32(1, steady(CORELY_GAS_NOX, DAY_SAMPLES));
}

static void test_gas_index_state_round_trips_for_voc(void)
{
    corely_gas_state_t state = {0, 0};
    corely_gas_state_t again = {0, 0};
    corely_gas_index_t other;

    (void)steady(CORELY_GAS_VOC, STEADY_SAMPLES);
    TEST_ASSERT_EQUAL(CORELY_OK, corely_gas_index_get_state(&gas, &state));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_gas_index_init(&other, CORELY_GAS_VOC));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_gas_index_set_state(&other, &state));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_gas_index_get_state(&other, &again));

    TEST_ASSERT_EQUAL_INT32(state.mean, again.mean);
    TEST_ASSERT_EQUAL_INT32(state.deviation, again.deviation);
}

static void test_gas_index_refuses_bad_arguments_and_nox_state(void)
{
    corely_gas_state_t state = {0, 0};
    int32_t index = 0;

    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_gas_index_init(NULL, CORELY_GAS_VOC));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_gas_index_init(&gas, (corely_gas_kind_t)7));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_gas_index_init(&gas, CORELY_GAS_NOX));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_gas_index_get_state(&gas, &state));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_gas_index_set_state(&gas, &state));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_gas_index_get_state(NULL, &state));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_gas_index_set_state(&gas, NULL));
    TEST_ASSERT_FALSE(corely_gas_index_process(NULL, 1U, &index));
    TEST_ASSERT_FALSE(corely_gas_index_process(&gas, 1U, NULL));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_gas_index_voc_matches_sensirions_vectors_within_one);
    RUN_TEST(test_gas_index_settles_where_sensirion_says_for_a_steady_signal);
    RUN_TEST(test_gas_index_holds_through_a_day_of_a_steady_signal);
    RUN_TEST(test_gas_index_state_round_trips_for_voc);
    RUN_TEST(test_gas_index_refuses_bad_arguments_and_nox_state);
    return UNITY_END();
}
