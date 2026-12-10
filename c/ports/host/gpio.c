#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "corely/host/gpio.h"
#include "corely/port/gpio.h"
#include "corely/status.h"

typedef enum
{
    PIN_UNUSED,
    PIN_INPUT,
    PIN_OUTPUT,
    PIN_PWM
} use_t;

typedef struct
{
    use_t use;
    corely_gpio_input_t input;
    uint32_t millivolts;
    uint16_t duty;
    bool high;
    bool driven;
} host_pin_t;

static host_pin_t pins[CORELY_HOST_GPIO_PINS];

void corely_host_gpio_reset(void)
{
    memset(pins, 0, sizeof(pins));
}

void corely_host_gpio_drive(uint8_t number, bool high)
{
    host_pin_t *pin = &pins[number];
    bool changed = pin->high != high;

    pin->high = high;
    pin->driven = true;
    if (changed && (pin->use == PIN_INPUT) && (pin->input.edge != NULL))
    {
        pin->input.edge(pin->input.context, number, high);
    }
}

bool corely_host_gpio_level(uint8_t number)
{
    return pins[number].high;
}

uint16_t corely_host_gpio_duty(uint8_t number)
{
    return pins[number].duty;
}

void corely_host_gpio_set_millivolts(uint8_t number, uint32_t millivolts)
{
    pins[number].millivolts = millivolts;
}

corely_status_t corely_gpio_input(const corely_gpio_input_t *input)
{
    if ((input == NULL) || (input->pin >= CORELY_HOST_GPIO_PINS))
    {
        return CORELY_E_INVALID;
    }
    host_pin_t *pin = &pins[input->pin];
    pin->use = PIN_INPUT;
    pin->input = *input;
    if (!pin->driven)
    {
        pin->high = input->pull == CORELY_PULL_UP;
    }
    return CORELY_OK;
}

bool corely_gpio_read(uint8_t number)
{
    return (number < CORELY_HOST_GPIO_PINS) && pins[number].high;
}

corely_status_t corely_gpio_output(uint8_t number, bool high)
{
    if (number >= CORELY_HOST_GPIO_PINS)
    {
        return CORELY_E_INVALID;
    }
    pins[number].use = PIN_OUTPUT;
    pins[number].high = high;
    return CORELY_OK;
}

void corely_gpio_write(uint8_t number, bool high)
{
    if ((number < CORELY_HOST_GPIO_PINS) && (pins[number].use == PIN_OUTPUT))
    {
        pins[number].high = high;
    }
}

corely_status_t corely_gpio_pwm(uint8_t number, uint16_t duty)
{
    if (number >= CORELY_HOST_GPIO_PINS)
    {
        return CORELY_E_INVALID;
    }
    pins[number].use = PIN_PWM;
    pins[number].duty = duty;
    return CORELY_OK;
}

corely_status_t corely_gpio_millivolts(uint8_t number, uint32_t *millivolts)
{
    if ((number >= CORELY_HOST_GPIO_PINS) || (millivolts == NULL))
    {
        return CORELY_E_INVALID;
    }
    *millivolts = pins[number].millivolts;
    return CORELY_OK;
}
