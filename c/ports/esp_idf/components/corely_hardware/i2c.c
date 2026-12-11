#include "corely/port/i2c.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "corely/esp/i2c.h"
#include "corely/status.h"
#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "esp_err.h"

#define ADDRESS_MAX 0x7FU
#define GLITCH_CYCLES 7U

static corely_esp_i2c_t bus;
static i2c_master_bus_handle_t controller;
static i2c_master_dev_handle_t device;

static void float_pins(void)
{
    const gpio_config_t floating = {
        .pin_bit_mask = (1ULL << bus.sda) | (1ULL << bus.scl),
        .mode = GPIO_MODE_INPUT,
    };

    (void)gpio_config(&floating);
}

static void close_bus(void)
{
    if (device != NULL)
    {
        (void)i2c_master_bus_rm_device(device);
        device = NULL;
    }
    if (controller != NULL)
    {
        (void)i2c_del_master_bus(controller);
        controller = NULL;
    }
    float_pins();
}

static corely_status_t open_bus(void)
{
    const i2c_master_bus_config_t pins = {
        .i2c_port = I2C_NUM_0,
        .sda_io_num = (gpio_num_t)bus.sda,
        .scl_io_num = (gpio_num_t)bus.scl,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = GLITCH_CYCLES,
    };
    const i2c_device_config_t speed = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .scl_speed_hz = bus.hertz,
    };

    if (device != NULL)
    {
        return CORELY_OK;
    }
    if ((i2c_new_master_bus(&pins, &controller) != ESP_OK) ||
        (i2c_master_bus_add_device(controller, &speed, &device) != ESP_OK))
    {
        close_bus();
        return CORELY_E_IO;
    }
    return CORELY_OK;
}

static bool is_usable(uint8_t pin)
{
    gpio_num_t number = (gpio_num_t)pin;

    return GPIO_IS_VALID_OUTPUT_GPIO(number);
}

corely_status_t corely_esp_i2c_start(const corely_esp_i2c_t *config)
{
    if ((config == NULL) || !is_usable(config->sda) || !is_usable(config->scl) ||
        (config->sda == config->scl) || (config->hertz == 0U))
    {
        return CORELY_E_INVALID;
    }
    if (bus.hertz != 0U)
    {
        return CORELY_E_STATE;
    }
    bus = *config;
    return CORELY_OK;
}

static esp_err_t move(const corely_i2c_transfer_t *transfer)
{
    int limit_ms = (int)transfer->timeout_ms;
    esp_err_t error = i2c_master_device_change_address(device, transfer->address, limit_ms);

    if (error != ESP_OK)
    {
        return error;
    }
    if (transfer->read_length == 0U)
    {
        return i2c_master_transmit(device, transfer->write, transfer->write_length, limit_ms);
    }
    if (transfer->write_length == 0U)
    {
        return i2c_master_receive(device, transfer->read, transfer->read_length, limit_ms);
    }
    return i2c_master_transmit_receive(device, transfer->write, transfer->write_length,
                                       transfer->read, transfer->read_length, limit_ms);
}

corely_status_t corely_i2c_transfer(const corely_i2c_transfer_t *transfer)
{
    if ((transfer == NULL) || (transfer->address > ADDRESS_MAX) ||
        ((transfer->write == NULL) && (transfer->write_length > 0U)) ||
        ((transfer->read == NULL) && (transfer->read_length > 0U)) ||
        ((transfer->write_length == 0U) && (transfer->read_length == 0U)) ||
        (transfer->timeout_ms > (uint32_t)INT32_MAX))
    {
        return CORELY_E_INVALID;
    }
    if (bus.hertz == 0U)
    {
        return CORELY_E_STATE;
    }
    corely_status_t status = open_bus();
    if (status != CORELY_OK)
    {
        return status;
    }
    esp_err_t error = move(transfer);
    if (error == ESP_ERR_TIMEOUT)
    {
        return CORELY_E_TIMEOUT;
    }
    return (error == ESP_OK) ? CORELY_OK : CORELY_E_IO;
}

corely_status_t corely_i2c_recover(void)
{
    if (bus.hertz == 0U)
    {
        return CORELY_E_STATE;
    }
    corely_status_t status = open_bus();
    if (status != CORELY_OK)
    {
        return status;
    }
    if ((i2c_master_bus_reset(controller) != ESP_OK) ||
        (gpio_get_level((gpio_num_t)bus.sda) == 0) || (gpio_get_level((gpio_num_t)bus.scl) == 0))
    {
        return CORELY_E_IO;
    }
    return CORELY_OK;
}

void corely_i2c_release(void)
{
    if (bus.hertz != 0U)
    {
        close_bus();
    }
}
