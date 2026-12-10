#ifndef CORELY_HOST_GPIO_H
#define CORELY_HOST_GPIO_H

#include <stdbool.h>
#include <stdint.h>

#include "corely/status.h"

#define CORELY_HOST_GPIO_PINS 32U

void corely_host_gpio_reset(void);

void corely_host_gpio_drive(uint8_t pin, bool high);

bool corely_host_gpio_level(uint8_t pin);

uint16_t corely_host_gpio_duty(uint8_t pin);

void corely_host_gpio_set_millivolts(uint8_t pin, uint32_t millivolts);

#endif
