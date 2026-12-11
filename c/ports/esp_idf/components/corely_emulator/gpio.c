#include "corely/port/gpio.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "corely/emulator.h"
#include "corely/status.h"

#define PINS 22U

typedef struct
{
    corely_gpio_input_t input;
    bool is_input;
    bool driven;
    bool high;
} pin_t;

static pin_t pins[PINS];
static uint32_t supply_mv;

static bool level(uint8_t pin)
{
    const pin_t *here = &pins[pin];

    return here->driven ? here->high : (here->is_input && (here->input.pull == CORELY_PULL_UP));
}

void corely_emulator_pin(uint8_t pin, bool high)
{
    if (pin < PINS)
    {
        pin_t *here = &pins[pin];
        bool before = level(pin);

        here->driven = true;
        here->high = high;
        if (here->is_input && (here->input.edge != NULL) && (before != high))
        {
            here->input.edge(here->input.context, pin, high);
        }
    }
}

void corely_emulator_millivolts(uint32_t millivolts)
{
    supply_mv = millivolts;
}

corely_status_t corely_gpio_input(const corely_gpio_input_t *input)
{
    if ((input == NULL) || (input->pin >= PINS))
    {
        return CORELY_E_INVALID;
    }
    pins[input->pin].input = *input;
    pins[input->pin].is_input = true;
    return CORELY_OK;
}

bool corely_gpio_read(uint8_t pin)
{
    return (pin < PINS) && level(pin);
}

corely_status_t corely_gpio_output(uint8_t pin, bool high)
{
    if (pin >= PINS)
    {
        return CORELY_E_INVALID;
    }
    pins[pin].is_input = false;
    pins[pin].driven = true;
    pins[pin].high = high;
    return CORELY_OK;
}

void corely_gpio_write(uint8_t pin, bool high)
{
    if ((pin < PINS) && pins[pin].driven && !pins[pin].is_input)
    {
        pins[pin].high = high;
    }
}

corely_status_t corely_gpio_pwm(uint8_t pin, uint16_t duty)
{
    return corely_gpio_output(pin, duty > 0U);
}

corely_status_t corely_gpio_millivolts(uint8_t pin, uint32_t *millivolts)
{
    if ((pin >= PINS) || (millivolts == NULL))
    {
        return CORELY_E_INVALID;
    }
    *millivolts = supply_mv;
    return CORELY_OK;
}
