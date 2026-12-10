#include "corely/port/i2c.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "corely/pico/i2c.h"
#include "corely/status.h"
#include "hardware/gpio.h"
#include "hardware/i2c.h"
#include "pico/error.h"
#include "pico/time.h"

#define ADDRESS_MAX 0x7FU
#define CLOCKS 9U
#define HALF_CLOCK_US 5U

static corely_pico_i2c_t bus;
static i2c_inst_t *controller;
static bool open;

static i2c_inst_t *controller_of(uint8_t pin)
{
    return (((pin >> 1U) & 1U) == 0U) ? i2c0 : i2c1;
}

static void let_go(uint8_t pin)
{
    gpio_set_dir(pin, GPIO_IN);
    sleep_us(HALF_CLOCK_US);
}

static void pull_low(uint8_t pin)
{
    gpio_put(pin, false);
    gpio_set_dir(pin, GPIO_OUT);
    sleep_us(HALF_CLOCK_US);
}

static void open_bus(void)
{
    (void)i2c_init(controller, bus.hertz);
    gpio_set_function(bus.sda, GPIO_FUNC_I2C);
    gpio_set_function(bus.scl, GPIO_FUNC_I2C);
    gpio_pull_up(bus.sda);
    gpio_pull_up(bus.scl);
    open = true;
}

static void close_bus(void)
{
    if (open)
    {
        i2c_deinit(controller);
        open = false;
    }
    gpio_init(bus.sda);
    gpio_init(bus.scl);
}

corely_status_t corely_pico_i2c_start(const corely_pico_i2c_t *config)
{
    if ((config == NULL) || (config->sda >= NUM_BANK0_GPIOS) || (config->scl >= NUM_BANK0_GPIOS) ||
        ((config->sda & 1U) != 0U) || ((config->scl & 1U) == 0U) || (config->hertz == 0U) ||
        (controller_of(config->sda) != controller_of(config->scl)))
    {
        return CORELY_E_INVALID;
    }
    if (controller != NULL)
    {
        return CORELY_E_STATE;
    }
    bus = *config;
    controller = controller_of(config->sda);
    return CORELY_OK;
}

static corely_status_t outcome(int result, size_t expected)
{
    if (result == PICO_ERROR_TIMEOUT)
    {
        close_bus();
        return CORELY_E_TIMEOUT;
    }
    return ((result >= 0) && ((size_t)result == expected)) ? CORELY_OK : CORELY_E_IO;
}

corely_status_t corely_i2c_transfer(const corely_i2c_transfer_t *transfer)
{
    corely_status_t status = CORELY_OK;

    if ((transfer == NULL) || (transfer->address > ADDRESS_MAX) ||
        ((transfer->write == NULL) && (transfer->write_length > 0U)) ||
        ((transfer->read == NULL) && (transfer->read_length > 0U)) ||
        ((transfer->write_length == 0U) && (transfer->read_length == 0U)))
    {
        return CORELY_E_INVALID;
    }
    if (controller == NULL)
    {
        return CORELY_E_STATE;
    }
    if (!open)
    {
        open_bus();
    }
    absolute_time_t until = make_timeout_time_ms(transfer->timeout_ms);
    if (transfer->write_length > 0U)
    {
        status = outcome(i2c_write_blocking_until(controller, transfer->address, transfer->write,
                                                  transfer->write_length,
                                                  transfer->read_length > 0U, until),
                         transfer->write_length);
    }
    if ((status == CORELY_OK) && (transfer->read_length > 0U))
    {
        status = outcome(i2c_read_blocking_until(controller, transfer->address, transfer->read,
                                                 transfer->read_length, false, until),
                         transfer->read_length);
    }
    return status;
}

corely_status_t corely_i2c_recover(void)
{
    if (controller == NULL)
    {
        return CORELY_E_STATE;
    }
    close_bus();
    gpio_pull_up(bus.sda);
    gpio_pull_up(bus.scl);
    let_go(bus.sda);
    let_go(bus.scl);
    for (uint32_t i = 0U; (i < CLOCKS) && !gpio_get(bus.sda); i++)
    {
        pull_low(bus.scl);
        let_go(bus.scl);
    }
    pull_low(bus.sda);
    let_go(bus.scl);
    let_go(bus.sda);
    return (gpio_get(bus.sda) && gpio_get(bus.scl)) ? CORELY_OK : CORELY_E_IO;
}

void corely_i2c_release(void)
{
    if (controller != NULL)
    {
        close_bus();
        gpio_disable_pulls(bus.sda);
        gpio_disable_pulls(bus.scl);
    }
}
