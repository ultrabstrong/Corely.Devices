#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "corely/gas_index.h"
#include "corely/status.h"
#include "sensirion_gas_index_algorithm.h"

corely_status_t corely_gas_index_init(corely_gas_index_t *gas, corely_gas_kind_t kind)
{
    if ((gas == NULL) || ((kind != CORELY_GAS_VOC) && (kind != CORELY_GAS_NOX)))
    {
        return CORELY_E_INVALID;
    }
    gas->kind = kind;
    GasIndexAlgorithm_init(&gas->params, (kind == CORELY_GAS_VOC)
                                             ? GasIndexAlgorithm_ALGORITHM_TYPE_VOC
                                             : GasIndexAlgorithm_ALGORITHM_TYPE_NOX);
    return CORELY_OK;
}

bool corely_gas_index_process(corely_gas_index_t *gas, uint16_t raw, int32_t *index)
{
    int32_t found = 0;

    if ((gas == NULL) || (index == NULL))
    {
        return false;
    }
    GasIndexAlgorithm_process(&gas->params, (int32_t)raw, &found);
    *index = found;
    return found > 0;
}

corely_status_t corely_gas_index_get_state(const corely_gas_index_t *gas, corely_gas_state_t *state)
{
    if ((gas == NULL) || (state == NULL) || (gas->kind != CORELY_GAS_VOC))
    {
        return CORELY_E_INVALID;
    }
    GasIndexAlgorithm_get_states(&gas->params, &state->mean, &state->deviation);
    return CORELY_OK;
}

corely_status_t corely_gas_index_set_state(corely_gas_index_t *gas, const corely_gas_state_t *state)
{
    if ((gas == NULL) || (state == NULL) || (gas->kind != CORELY_GAS_VOC))
    {
        return CORELY_E_INVALID;
    }
    GasIndexAlgorithm_set_states(&gas->params, state->mean, state->deviation);
    return CORELY_OK;
}
