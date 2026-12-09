#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "corely/light.h"
#include "corely/status.h"
#include "corely/time.h"
#include "wave.h"

#define LEVEL_PER_UNIT 257U
#define Q16_SHIFT 16U
#define DEGREES 360U

corely_status_t corely_light_init(corely_light_t *light, const corely_light_config_t *config)
{
    if ((light == NULL) || (config == NULL) || (config->brightness > CORELY_LIGHT_ONE))
    {
        return CORELY_E_INVALID;
    }
    for (size_t i = 0U; i < CORELY_LIGHT_CHANNELS; i++)
    {
        if (config->channel_scale[i] > CORELY_LIGHT_ONE)
        {
            return CORELY_E_INVALID;
        }
    }
    light->config = *config;
    light->current = NULL;
    light->started_at = 0U;
    light->flash_ms = 0U;
    light->flashing = false;
    return CORELY_OK;
}

static uint32_t sequence_length(const corely_light_pattern_t *pattern)
{
    uint32_t total = 0U;

    for (uint8_t i = 0U; i < pattern->step_count; i++)
    {
        if (pattern->steps[i].ms > (UINT32_MAX - total))
        {
            return 0U;
        }
        total += pattern->steps[i].ms;
    }
    return total;
}

corely_status_t corely_light_pattern_check(const corely_light_pattern_t *pattern)
{
    if (pattern == NULL)
    {
        return CORELY_E_INVALID;
    }
    switch (pattern->kind)
    {
        case CORELY_LIGHT_STEADY:
            return CORELY_OK;
        case CORELY_LIGHT_BLINK:
        case CORELY_LIGHT_PULSE:
            return (pattern->period_ms > 0U) ? CORELY_OK : CORELY_E_INVALID;
        case CORELY_LIGHT_SEQUENCE:
            if ((pattern->steps == NULL) || (pattern->step_count == 0U))
            {
                return CORELY_E_INVALID;
            }
            return (sequence_length(pattern) > 0U) ? CORELY_OK : CORELY_E_INVALID;
        default:
            return CORELY_E_INVALID;
    }
}

static bool outranked(const corely_light_t *light, const corely_light_pattern_t *pattern)
{
    const corely_light_pattern_t *current = light->current;

    return (current != NULL) && (current != pattern) && (current->rank < pattern->rank);
}

bool corely_light_show(corely_light_t *light, const corely_light_request_t *request,
                       uint32_t now_ms)
{
    if ((light == NULL) || (request == NULL) ||
        (corely_light_pattern_check(request->pattern) != CORELY_OK))
    {
        return false;
    }
    if (!request->force && outranked(light, request->pattern))
    {
        return false;
    }
    light->current = request->pattern;
    light->started_at = now_ms;
    light->flashing = request->duration_ms > 0U;
    light->flash_ms = request->duration_ms;
    return true;
}

void corely_light_off(corely_light_t *light)
{
    if (light != NULL)
    {
        light->current = NULL;
        light->flashing = false;
    }
}

void corely_light_end(corely_light_t *light, const corely_light_pattern_t *pattern)
{
    if ((light != NULL) && (pattern != NULL) && (light->current == pattern))
    {
        corely_light_off(light);
    }
}

const corely_light_pattern_t *corely_light_current(const corely_light_t *light)
{
    return (light == NULL) ? NULL : light->current;
}

static uint32_t pulse_step_ms(const corely_light_pattern_t *pattern)
{
    uint32_t step = pattern->period_ms / CORELY_LIGHT_PULSE_STEPS;

    return (step == 0U) ? 1U : step;
}

static uint32_t sequence_fraction(const corely_light_pattern_t *pattern, uint32_t elapsed,
                                  uint32_t *wait)
{
    uint32_t length = sequence_length(pattern);

    *wait = CORELY_LIGHT_IDLE;
    if (length == 0U)
    {
        return 0U;
    }
    uint32_t position = elapsed % length;

    for (uint8_t i = 0U; i < pattern->step_count; i++)
    {
        if (position < pattern->steps[i].ms)
        {
            *wait = pattern->steps[i].ms - position;
            return pattern->steps[i].lit ? CORELY_LIGHT_ONE : 0U;
        }
        position -= pattern->steps[i].ms;
    }
    *wait = 1U;
    return 0U;
}

static uint32_t fraction(const corely_light_t *light, uint32_t now_ms, uint32_t *wait)
{
    const corely_light_pattern_t *pattern = light->current;
    uint32_t elapsed = corely_ms_since(now_ms, light->started_at);

    *wait = CORELY_LIGHT_IDLE;
    if (pattern == NULL)
    {
        return 0U;
    }
    switch (pattern->kind)
    {
        case CORELY_LIGHT_BLINK:
            *wait = pattern->period_ms - (elapsed % pattern->period_ms);
            return (((elapsed / pattern->period_ms) % 2U) == 0U) ? CORELY_LIGHT_ONE : 0U;
        case CORELY_LIGHT_PULSE:
        {
            uint32_t step_ms = pulse_step_ms(pattern);
            uint32_t start =
                ((((uint32_t)pattern->start_degrees % DEGREES) * CORELY_LIGHT_PULSE_STEPS) +
                 (DEGREES / 2U)) /
                DEGREES;
            *wait = step_ms - (elapsed % step_ms);
            return corely_light_sine[(start + (elapsed / step_ms)) % CORELY_LIGHT_PULSE_STEPS];
        }
        case CORELY_LIGHT_SEQUENCE:
            return sequence_fraction(pattern, elapsed, wait);
        case CORELY_LIGHT_STEADY:
        default:
            return CORELY_LIGHT_ONE;
    }
}

static void paint(const corely_light_config_t *config, const uint8_t colour[CORELY_LIGHT_CHANNELS],
                  uint32_t level, corely_light_output_t *output)
{
    for (size_t i = 0U; i < CORELY_LIGHT_CHANNELS; i++)
    {
        uint64_t scaled = (uint64_t)colour[i] * LEVEL_PER_UNIT;
        scaled = (scaled * config->channel_scale[i]) >> Q16_SHIFT;
        scaled = (scaled * config->brightness) >> Q16_SHIFT;
        scaled = (scaled * level) >> Q16_SHIFT;
        if (scaled > CORELY_LIGHT_DUTY_MAX)
        {
            scaled = CORELY_LIGHT_DUTY_MAX;
        }
        output->duty[i] =
            config->active_low ? (uint16_t)(CORELY_LIGHT_DUTY_MAX - scaled) : (uint16_t)scaled;
    }
}

static void expire(corely_light_t *light, uint32_t now_ms)
{
    if (light->flashing && corely_ms_elapsed(now_ms, light->started_at, light->flash_ms))
    {
        corely_light_off(light);
    }
}

void corely_light_output(corely_light_t *light, uint32_t now_ms, corely_light_output_t *output)
{
    uint32_t wait = 0U;

    if ((light == NULL) || (output == NULL))
    {
        return;
    }
    expire(light, now_ms);
    uint32_t level = fraction(light, now_ms, &wait);
    uint8_t colour[CORELY_LIGHT_CHANNELS] = {0U, 0U, 0U};
    if (light->current != NULL)
    {
        colour[0] = light->current->colour.red;
        colour[1] = light->current->colour.green;
        colour[2] = light->current->colour.blue;
    }
    paint(&light->config, colour, level, output);
}

uint32_t corely_light_wait_ms(const corely_light_t *light, uint32_t now_ms)
{
    uint32_t wait = CORELY_LIGHT_IDLE;

    if (light == NULL)
    {
        return wait;
    }
    (void)fraction(light, now_ms, &wait);
    if (light->flashing)
    {
        uint32_t gone = corely_ms_since(now_ms, light->started_at);
        uint32_t left = (gone >= light->flash_ms) ? 0U : (light->flash_ms - gone);
        wait = (left < wait) ? left : wait;
    }
    return wait;
}
