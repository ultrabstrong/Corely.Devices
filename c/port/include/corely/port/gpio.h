#ifndef CORELY_PORT_GPIO_H
#define CORELY_PORT_GPIO_H

#include <stdbool.h>
#include <stdint.h>

#include "corely/status.h"

typedef enum
{
    CORELY_PULL_NONE,
    CORELY_PULL_UP,
    CORELY_PULL_DOWN
} corely_pull_t;

typedef void (*corely_gpio_edge_t)(void *context, uint8_t pin, bool high);

typedef struct
{
    uint8_t pin;
    corely_pull_t pull;
    corely_gpio_edge_t edge;
    void *context;
} corely_gpio_input_t;

CORELY_MUST_CHECK corely_status_t corely_gpio_input(const corely_gpio_input_t *input);

bool corely_gpio_read(uint8_t pin);

CORELY_MUST_CHECK corely_status_t corely_gpio_output(uint8_t pin, bool high);

void corely_gpio_write(uint8_t pin, bool high);

CORELY_MUST_CHECK corely_status_t corely_gpio_pwm(uint8_t pin, uint16_t duty);

CORELY_MUST_CHECK corely_status_t corely_gpio_millivolts(uint8_t pin, uint32_t *millivolts);

#endif
