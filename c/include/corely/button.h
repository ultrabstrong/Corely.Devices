#ifndef CORELY_BUTTON_H
#define CORELY_BUTTON_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "corely/status.h"

#define CORELY_BUTTON_HOLDS_MAX 4U
#define CORELY_BUTTON_IDLE UINT32_MAX

typedef enum
{
    CORELY_BUTTON_PRESS = 1,
    CORELY_BUTTON_HOLD,
    CORELY_BUTTON_RELEASE
} corely_button_kind_t;

typedef struct
{
    corely_button_kind_t kind;
    uint8_t hold;
} corely_button_event_t;

typedef struct
{
    uint32_t debounce_ms;
    uint32_t holds_ms[CORELY_BUTTON_HOLDS_MAX];
    uint8_t hold_count;
} corely_button_config_t;

typedef struct
{
    corely_button_config_t config;
    uint32_t raw_since;
    uint32_t pressed_at;
    uint8_t holds_reached;
    bool raw;
    bool stable;
    bool armed;
    bool press_due;
} corely_button_t;

CORELY_MUST_CHECK corely_status_t corely_button_init(corely_button_t *button,
                                                     const corely_button_config_t *config,
                                                     uint32_t now_ms, bool pressed);

void corely_button_input(corely_button_t *button, uint32_t now_ms, bool pressed);

bool corely_button_next(corely_button_t *button, uint32_t now_ms, corely_button_event_t *event);

uint32_t corely_button_wait_ms(const corely_button_t *button, uint32_t now_ms);

#endif
