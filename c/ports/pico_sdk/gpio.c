#include "corely/port/gpio.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "corely/status.h"
#include "hardware/adc.h"
#include "hardware/gpio.h"
#include "hardware/irq.h"
#include "hardware/pwm.h"

#define EDGES ((uint32_t)GPIO_IRQ_EDGE_RISE | (uint32_t)GPIO_IRQ_EDGE_FALL)
#define PWM_TOP (UINT16_MAX - 1U)
#define ADC_PINS 4U
#define ADC_SAMPLES 16U
#define ADC_TOP 4095U
#define ADC_REFERENCE_MV 3300U

static corely_gpio_input_t inputs[NUM_BANK0_GPIOS];
static uint32_t slices;
static bool adc_started;

static void edge(uint pin, uint32_t events)
{
    const corely_gpio_input_t *input = &inputs[pin];

    (void)events;
    if (input->edge != NULL)
    {
        input->edge(input->context, input->pin, gpio_get(pin));
    }
}

corely_status_t corely_gpio_input(const corely_gpio_input_t *input)
{
    if ((input == NULL) || (input->pin >= NUM_BANK0_GPIOS))
    {
        return CORELY_E_INVALID;
    }
    gpio_set_irq_enabled(input->pin, EDGES, false);
    inputs[input->pin] = *input;
    gpio_init(input->pin);
    gpio_set_pulls(input->pin, input->pull == CORELY_PULL_UP, input->pull == CORELY_PULL_DOWN);
    if (input->edge != NULL)
    {
        gpio_set_irq_callback(edge);
        gpio_set_irq_enabled(input->pin, EDGES, true);
        irq_set_enabled(IO_IRQ_BANK0, true);
    }
    return CORELY_OK;
}

bool corely_gpio_read(uint8_t pin)
{
    return (pin < NUM_BANK0_GPIOS) && gpio_get(pin);
}

corely_status_t corely_gpio_output(uint8_t pin, bool high)
{
    if (pin >= NUM_BANK0_GPIOS)
    {
        return CORELY_E_INVALID;
    }
    gpio_set_irq_enabled(pin, EDGES, false);
    gpio_put(pin, high);
    gpio_set_dir(pin, GPIO_OUT);
    gpio_set_function(pin, GPIO_FUNC_SIO);
    return CORELY_OK;
}

void corely_gpio_write(uint8_t pin, bool high)
{
    if ((pin < NUM_BANK0_GPIOS) && (gpio_get_function(pin) == GPIO_FUNC_SIO) &&
        gpio_is_dir_out(pin))
    {
        gpio_put(pin, high);
    }
}

corely_status_t corely_gpio_pwm(uint8_t pin, uint16_t duty)
{
    if (pin >= NUM_BANK0_GPIOS)
    {
        return CORELY_E_INVALID;
    }
    uint slice = pwm_gpio_to_slice_num(pin);
    pwm_set_gpio_level(pin, duty);
    if ((slices & (1UL << slice)) == 0U)
    {
        pwm_set_wrap(slice, (uint16_t)PWM_TOP);
        pwm_set_enabled(slice, true);
        slices |= 1UL << slice;
    }
    gpio_set_function(pin, GPIO_FUNC_PWM);
    return CORELY_OK;
}

corely_status_t corely_gpio_millivolts(uint8_t pin, uint32_t *millivolts)
{
    uint32_t sum = 0U;

    if ((pin < ADC_BASE_PIN) || (pin >= (ADC_BASE_PIN + ADC_PINS)) || (millivolts == NULL))
    {
        return CORELY_E_INVALID;
    }
    if (!adc_started)
    {
        adc_init();
        adc_started = true;
    }
    adc_gpio_init(pin);
    adc_select_input((uint)pin - ADC_BASE_PIN);
    for (uint32_t i = 0U; i < ADC_SAMPLES; i++)
    {
        sum += adc_read();
    }
    *millivolts = (sum * ADC_REFERENCE_MV) / (ADC_SAMPLES * ADC_TOP);
    return CORELY_OK;
}
