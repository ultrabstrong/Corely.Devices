#ifndef CORELY_GAS_INDEX_H
#define CORELY_GAS_INDEX_H

#include <stdbool.h>
#include <stdint.h>

#include "corely/status.h"
#include "sensirion_gas_index_algorithm.h"

typedef enum
{
    CORELY_GAS_VOC = 1,
    CORELY_GAS_NOX
} corely_gas_kind_t;

typedef struct
{
    int32_t mean;
    int32_t deviation;
} corely_gas_state_t;

typedef struct
{
    GasIndexAlgorithmParams params;
    corely_gas_kind_t kind;
} corely_gas_index_t;

CORELY_MUST_CHECK corely_status_t corely_gas_index_init(corely_gas_index_t *gas,
                                                        corely_gas_kind_t kind);

bool corely_gas_index_process(corely_gas_index_t *gas, uint16_t raw, int32_t *index);

CORELY_MUST_CHECK corely_status_t corely_gas_index_get_state(const corely_gas_index_t *gas,
                                                             corely_gas_state_t *state);

CORELY_MUST_CHECK corely_status_t corely_gas_index_set_state(corely_gas_index_t *gas,
                                                             const corely_gas_state_t *state);

#endif
