#ifndef CORELY_SAMPLER_H
#define CORELY_SAMPLER_H

#include <stddef.h>
#include <stdint.h>

#include "corely/log.h"
#include "corely/status.h"

#define CORELY_SENSOR_VALUES_MAX 4U

typedef struct
{
    int32_t value[CORELY_SENSOR_VALUES_MAX];
    uint8_t count;
} corely_sensor_values_t;

typedef corely_status_t (*corely_sensor_open_t)(void *context);
typedef corely_status_t (*corely_sensor_read_t)(void *context, corely_sensor_values_t *values);
typedef corely_status_t (*corely_bus_recover_t)(void *context);

typedef struct
{
    const char *name;
    corely_sensor_open_t open;
    corely_sensor_read_t read;
    void *context;
    uint32_t stuck_after;
} corely_sensor_part_t;

typedef struct
{
    const corely_sensor_part_t *part;
    corely_incident_t incident;
    corely_sensor_values_t latest;
    corely_sensor_values_t last;
    corely_status_t error;
    uint32_t failures;
    uint32_t consecutive;
    uint32_t reopens;
    uint32_t repeats;
    uint32_t good;
} corely_sensor_t;

typedef struct
{
    const corely_logger_t *logger;
    uint32_t reopen_after;
    uint32_t steady_after;
    corely_bus_recover_t recover;
    void *recover_context;
} corely_sampler_config_t;

typedef struct
{
    corely_sampler_config_t config;
    corely_sensor_t *sensors;
    size_t count;
    corely_incident_t bus;
    uint32_t all_failing;
    uint32_t bus_recoveries;
} corely_sampler_t;

CORELY_MUST_CHECK corely_status_t corely_sampler_init(corely_sampler_t *sampler,
                                                      const corely_sampler_config_t *config,
                                                      const corely_sensor_part_t *parts,
                                                      corely_sensor_t *sensors, size_t count);

void corely_sampler_sample(corely_sampler_t *sampler);

CORELY_MUST_CHECK corely_status_t corely_sampler_latest(const corely_sampler_t *sampler,
                                                        size_t index,
                                                        corely_sensor_values_t *values);

#endif
