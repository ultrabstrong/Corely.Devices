#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "corely/log.h"
#include "corely/sampler.h"
#include "corely/status.h"

static const char stuck_reason[] = "the same reading over and over";
static const char bus_name[] = "I2C bus";

static void failed(corely_sensor_t *sensor, corely_status_t error, const char *reason)
{
    memset(&sensor->latest, 0, sizeof(sensor->latest));
    sensor->error = error;
    if (sensor->failures < UINT32_MAX)
    {
        sensor->failures++;
    }
    if (sensor->consecutive < UINT32_MAX)
    {
        sensor->consecutive++;
    }
    sensor->good = 0U;
    (void)corely_incident_failed(&sensor->incident, reason);
}

static bool same(const corely_sensor_values_t *left, const corely_sensor_values_t *right)
{
    return (left->count == right->count) &&
           (memcmp(left->value, right->value, sizeof(left->value)) == 0);
}

static bool stuck(corely_sensor_t *sensor, const corely_sensor_values_t *values)
{
    if (sensor->part->stuck_after == 0U)
    {
        return false;
    }
    sensor->repeats = same(values, &sensor->last) ? (sensor->repeats + 1U) : 0U;
    sensor->last = *values;
    return sensor->repeats >= sensor->part->stuck_after;
}

static void succeeded(corely_sensor_t *sensor, const corely_sensor_values_t *values,
                      uint32_t steady_after)
{
    sensor->latest = *values;
    sensor->error = CORELY_OK;
    sensor->consecutive = 0U;
    if (sensor->incident.count == 0U)
    {
        return;
    }
    sensor->good++;
    if (sensor->good >= steady_after)
    {
        (void)corely_incident_recovered(&sensor->incident);
        sensor->good = 0U;
    }
}

static void update(corely_sensor_t *sensor, uint32_t steady_after)
{
    corely_sensor_values_t values;

    memset(&values, 0, sizeof(values));
    corely_status_t status = sensor->part->read(sensor->part->context, &values);
    if ((status == CORELY_OK) && (values.count > CORELY_SENSOR_VALUES_MAX))
    {
        status = CORELY_E_TOO_LARGE;
    }
    if (status != CORELY_OK)
    {
        failed(sensor, status, corely_status_name(status));
    }
    else if (stuck(sensor, &values))
    {
        failed(sensor, CORELY_E_STATE, stuck_reason);
    }
    else
    {
        succeeded(sensor, &values, steady_after);
    }
}

static void reopen(corely_sensor_t *sensor)
{
    if (sensor->part->open(sensor->part->context) != CORELY_OK)
    {
        return;
    }
    if (sensor->reopens < UINT32_MAX)
    {
        sensor->reopens++;
    }
    memset(&sensor->last, 0, sizeof(sensor->last));
    sensor->repeats = 0U;
}

static bool every_one_failing(const corely_sampler_t *sampler)
{
    for (size_t i = 0U; i < sampler->count; i++)
    {
        if (sampler->sensors[i].consecutive == 0U)
        {
            return false;
        }
    }
    return sampler->count > 0U;
}

static void recover_bus(corely_sampler_t *sampler)
{
    corely_status_t status = sampler->config.recover(sampler->config.recover_context);

    (void)corely_incident_failed(&sampler->bus, corely_status_name(status));
    if ((status == CORELY_OK) && (sampler->bus_recoveries < UINT32_MAX))
    {
        sampler->bus_recoveries++;
    }
    for (size_t i = 0U; i < sampler->count; i++)
    {
        reopen(&sampler->sensors[i]);
    }
}

static void recover(corely_sampler_t *sampler)
{
    uint32_t every = sampler->config.reopen_after;

    if (every_one_failing(sampler))
    {
        sampler->all_failing++;
    }
    else
    {
        sampler->all_failing = 0U;
        (void)corely_incident_recovered(&sampler->bus);
    }
    if ((sampler->config.recover != NULL) && (sampler->all_failing > 0U) &&
        ((sampler->all_failing % every) == 0U))
    {
        recover_bus(sampler);
        return;
    }
    for (size_t i = 0U; i < sampler->count; i++)
    {
        corely_sensor_t *sensor = &sampler->sensors[i];
        if ((sensor->consecutive > 0U) && ((sensor->consecutive % every) == 0U))
        {
            reopen(sensor);
        }
    }
}

static bool parts_valid(const corely_sensor_part_t *parts, size_t count)
{
    for (size_t i = 0U; i < count; i++)
    {
        if ((parts[i].name == NULL) || (parts[i].open == NULL) || (parts[i].read == NULL))
        {
            return false;
        }
    }
    return true;
}

corely_status_t corely_sampler_init(corely_sampler_t *sampler,
                                    const corely_sampler_config_t *config,
                                    const corely_sensor_part_t *parts, corely_sensor_t *sensors,
                                    size_t count)
{
    if ((sampler == NULL) || (config == NULL) || (config->logger == NULL) ||
        (config->reopen_after == 0U) || ((count > 0U) && ((parts == NULL) || (sensors == NULL))) ||
        !parts_valid(parts, count))
    {
        return CORELY_E_INVALID;
    }
    memset(sampler, 0, sizeof(*sampler));
    sampler->config = *config;
    sampler->sensors = sensors;
    sampler->count = count;
    corely_status_t status = corely_incident_init(&sampler->bus, config->logger, bus_name, 0U);
    for (size_t i = 0U; (i < count) && (status == CORELY_OK); i++)
    {
        memset(&sensors[i], 0, sizeof(sensors[i]));
        sensors[i].part = &parts[i];
        sensors[i].error = CORELY_E_STATE;
        status = corely_incident_init(&sensors[i].incident, config->logger, parts[i].name, 0U);
        corely_status_t opened = parts[i].open(parts[i].context);
        if (opened != CORELY_OK)
        {
            failed(&sensors[i], opened, corely_status_name(opened));
        }
    }
    return status;
}

void corely_sampler_sample(corely_sampler_t *sampler)
{
    if (sampler == NULL)
    {
        return;
    }
    for (size_t i = 0U; i < sampler->count; i++)
    {
        update(&sampler->sensors[i], sampler->config.steady_after);
    }
    recover(sampler);
}

corely_status_t corely_sampler_latest(const corely_sampler_t *sampler, size_t index,
                                      corely_sensor_values_t *values)
{
    if ((sampler == NULL) || (values == NULL) || (index >= sampler->count))
    {
        return CORELY_E_INVALID;
    }
    const corely_sensor_t *sensor = &sampler->sensors[index];
    if (sensor->error == CORELY_OK)
    {
        *values = sensor->latest;
    }
    return sensor->error;
}
