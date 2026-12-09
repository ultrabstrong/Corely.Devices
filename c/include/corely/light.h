#ifndef CORELY_LIGHT_H
#define CORELY_LIGHT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "corely/status.h"

#define CORELY_LIGHT_CHANNELS 3U
#define CORELY_LIGHT_ONE 65536U
#define CORELY_LIGHT_DUTY_MAX 65535U
#define CORELY_LIGHT_IDLE UINT32_MAX

typedef enum
{
    CORELY_LIGHT_STEADY = 1,
    CORELY_LIGHT_BLINK,
    CORELY_LIGHT_PULSE,
    CORELY_LIGHT_SEQUENCE
} corely_light_kind_t;

typedef struct
{
    uint8_t red;
    uint8_t green;
    uint8_t blue;
} corely_rgb_t;

typedef struct
{
    uint32_t ms;
    bool lit;
} corely_light_step_t;

typedef struct
{
    corely_light_kind_t kind;
    corely_rgb_t colour;
    uint32_t period_ms;
    uint16_t start_degrees;
    const corely_light_step_t *steps;
    uint8_t step_count;
    uint8_t rank;
} corely_light_pattern_t;

typedef struct
{
    const corely_light_pattern_t *pattern;
    uint32_t duration_ms;
    bool force;
} corely_light_request_t;

typedef struct
{
    uint32_t channel_scale[CORELY_LIGHT_CHANNELS];
    uint32_t brightness;
    bool active_low;
} corely_light_config_t;

typedef struct
{
    uint16_t duty[CORELY_LIGHT_CHANNELS];
} corely_light_output_t;

typedef struct
{
    corely_light_config_t config;
    const corely_light_pattern_t *current;
    uint32_t started_at;
    uint32_t flash_ms;
    bool flashing;
} corely_light_t;

CORELY_MUST_CHECK corely_status_t corely_light_init(corely_light_t *light,
                                                    const corely_light_config_t *config);

CORELY_MUST_CHECK corely_status_t corely_light_pattern_check(const corely_light_pattern_t *pattern);

bool corely_light_show(corely_light_t *light, const corely_light_request_t *request,
                       uint32_t now_ms);

void corely_light_off(corely_light_t *light);

void corely_light_end(corely_light_t *light, const corely_light_pattern_t *pattern);

const corely_light_pattern_t *corely_light_current(const corely_light_t *light);

void corely_light_output(corely_light_t *light, uint32_t now_ms, corely_light_output_t *output);

uint32_t corely_light_wait_ms(const corely_light_t *light, uint32_t now_ms);

#endif
