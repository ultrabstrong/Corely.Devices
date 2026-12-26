#include "corely/port/gpio.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "corely/status.h"
#include "driver/gpio.h"
#include "driver/ledc.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_err.h"
#include "esp_pm.h"
#include "hal/gpio_types.h"
#include "sleep.h"

#define PWM_HERTZ 5000U
#define PWM_BITS LEDC_TIMER_13_BIT
#define PWM_TOP (1UL << 13U)
#define HALF_DUTY (UINT16_MAX / 2U)
#define ADC_SAMPLES 16U

typedef enum
{
    PIN_UNUSED,
    PIN_INPUT,
    PIN_OUTPUT,
    PIN_PWM
} pin_use_t;

typedef struct
{
    pin_use_t use;
    uint16_t duty;
    corely_gpio_input_t input;
} pin_t;

static pin_t pins[GPIO_NUM_MAX];
static uint8_t channels[LEDC_CHANNEL_MAX];
static size_t channel_count;
static bool interrupts;
static esp_pm_lock_handle_t awake;
static bool kept_awake;
static adc_oneshot_unit_handle_t adc;
static adc_cali_handle_t calibration;

static bool is_usable(uint8_t pin)
{
    gpio_num_t number = (gpio_num_t)pin;

    return GPIO_IS_VALID_OUTPUT_GPIO(number);
}

static void keep_through_doze(uint8_t pin)
{
    (void)gpio_sleep_sel_dis((gpio_num_t)pin);
    (void)gpio_hold_dis((gpio_num_t)pin);
}

static bool is_dimmed(const pin_t *pin)
{
    return (pin->use == PIN_PWM) && (pin->duty != 0U) && (pin->duty != UINT16_MAX);
}

static void stay_awake(bool wanted)
{
    if ((awake == NULL) && (esp_pm_lock_create(ESP_PM_APB_FREQ_MAX, 0, "light", &awake) != ESP_OK))
    {
        awake = NULL;
        return;
    }
    if (wanted && !kept_awake)
    {
        kept_awake = esp_pm_lock_acquire(awake) == ESP_OK;
    }
    else if (!wanted && kept_awake)
    {
        kept_awake = esp_pm_lock_release(awake) != ESP_OK;
    }
    else
    {
    }
}

static void stay_awake_while_dimmed(void)
{
    bool dimmed = false;

    for (size_t i = 0U; i < channel_count; i++)
    {
        dimmed = dimmed || is_dimmed(&pins[channels[i]]);
    }
    stay_awake(dimmed);
}

static bool watch_for_change(uint8_t pin, bool high)
{
    return gpio_wakeup_enable((gpio_num_t)pin, high ? GPIO_INTR_LOW_LEVEL : GPIO_INTR_HIGH_LEVEL) ==
           ESP_OK;
}

static void edge(void *context)
{
    const corely_gpio_input_t *input = context;
    bool high = gpio_get_level((gpio_num_t)input->pin) != 0;

    (void)watch_for_change(input->pin, high);
    input->edge(input->context, input->pin, high);
}

static void stop_edges(uint8_t pin)
{
    if ((pins[pin].use == PIN_INPUT) && (pins[pin].input.edge != NULL))
    {
        (void)gpio_intr_disable((gpio_num_t)pin);
        (void)gpio_isr_handler_remove((gpio_num_t)pin);
        (void)gpio_wakeup_disable((gpio_num_t)pin);
    }
}

static void make_output(uint8_t pin, bool high)
{
    gpio_num_t number = (gpio_num_t)pin;

    (void)gpio_set_level(number, high ? 1U : 0U);
    (void)gpio_set_pull_mode(number, GPIO_FLOATING);
    (void)gpio_set_direction(number, GPIO_MODE_OUTPUT);
}

static void hold_outputs(void)
{
    for (uint8_t pin = 0U; pin < (uint8_t)GPIO_NUM_MAX; pin++)
    {
        if (pins[pin].use == PIN_PWM)
        {
            make_output(pin, pins[pin].duty > HALF_DUTY);
        }
        if ((pins[pin].use == PIN_PWM) || (pins[pin].use == PIN_OUTPUT))
        {
            (void)gpio_hold_en((gpio_num_t)pin);
        }
    }
    gpio_deep_sleep_hold_en();
}

static corely_status_t listen(uint8_t pin)
{
    if (!interrupts)
    {
        interrupts = gpio_install_isr_service(0) == ESP_OK;
    }
    return (interrupts &&
            (gpio_isr_handler_add((gpio_num_t)pin, edge, &pins[pin].input) == ESP_OK) &&
            watch_for_change(pin, gpio_get_level((gpio_num_t)pin) != 0) &&
            (gpio_intr_enable((gpio_num_t)pin) == ESP_OK))
               ? CORELY_OK
               : CORELY_E_IO;
}

corely_status_t corely_gpio_input(const corely_gpio_input_t *input)
{
    if ((input == NULL) || !is_usable(input->pin))
    {
        return CORELY_E_INVALID;
    }
    const gpio_config_t wanted = {
        .pin_bit_mask = 1ULL << input->pin,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = (input->pull == CORELY_PULL_UP) ? GPIO_PULLUP_ENABLE : GPIO_PULLUP_DISABLE,
        .pull_down_en =
            (input->pull == CORELY_PULL_DOWN) ? GPIO_PULLDOWN_ENABLE : GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    stop_edges(input->pin);
    pins[input->pin].use = PIN_INPUT;
    pins[input->pin].input = *input;
    stay_awake_while_dimmed();
    if (gpio_config(&wanted) != ESP_OK)
    {
        return CORELY_E_IO;
    }
    keep_through_doze(input->pin);
    return (input->edge != NULL) ? listen(input->pin) : CORELY_OK;
}

bool corely_gpio_read(uint8_t pin)
{
    return is_usable(pin) && (gpio_get_level((gpio_num_t)pin) != 0);
}

corely_status_t corely_gpio_output(uint8_t pin, bool high)
{
    if (!is_usable(pin))
    {
        return CORELY_E_INVALID;
    }
    stop_edges(pin);
    esp_prepare_for_sleep(ESP_PREPARE_PINS, hold_outputs);
    pins[pin].use = PIN_OUTPUT;
    stay_awake_while_dimmed();
    make_output(pin, high);
    keep_through_doze(pin);
    return CORELY_OK;
}

void corely_gpio_write(uint8_t pin, bool high)
{
    if (is_usable(pin) && (pins[pin].use == PIN_OUTPUT))
    {
        (void)gpio_set_level((gpio_num_t)pin, high ? 1U : 0U);
    }
}

static bool start_timer(void)
{
    const ledc_timer_config_t timer = {
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .duty_resolution = PWM_BITS,
        .timer_num = LEDC_TIMER_0,
        .freq_hz = PWM_HERTZ,
        .clk_cfg = LEDC_AUTO_CLK,
    };

    return ledc_timer_config(&timer) == ESP_OK;
}

static corely_status_t find_channel(uint8_t pin, ledc_channel_t *channel)
{
    size_t at = 0U;

    while ((at < channel_count) && (channels[at] != pin))
    {
        at++;
    }
    if (at == (size_t)LEDC_CHANNEL_MAX)
    {
        return CORELY_E_FULL;
    }
    if (at == channel_count)
    {
        if ((at == 0U) && !start_timer())
        {
            return CORELY_E_IO;
        }
        channels[at] = pin;
        channel_count++;
    }
    *channel = (ledc_channel_t)at;
    return CORELY_OK;
}

static bool start_pwm(uint8_t pin, ledc_channel_t channel, uint32_t duty)
{
    const ledc_channel_config_t wanted = {
        .gpio_num = pin,
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .channel = channel,
        .timer_sel = LEDC_TIMER_0,
        .duty = duty,
    };

    if (ledc_channel_config(&wanted) != ESP_OK)
    {
        return false;
    }
    keep_through_doze(pin);
    return true;
}

static bool change_pwm(ledc_channel_t channel, uint32_t duty)
{
    return (ledc_set_duty(LEDC_LOW_SPEED_MODE, channel, duty) == ESP_OK) &&
           (ledc_update_duty(LEDC_LOW_SPEED_MODE, channel) == ESP_OK);
}

corely_status_t corely_gpio_pwm(uint8_t pin, uint16_t duty)
{
    ledc_channel_t channel = LEDC_CHANNEL_0;
    uint32_t steps = (((uint32_t)duty * PWM_TOP) + HALF_DUTY) / UINT16_MAX;

    if (!is_usable(pin))
    {
        return CORELY_E_INVALID;
    }
    corely_status_t status = find_channel(pin, &channel);
    if (status != CORELY_OK)
    {
        return status;
    }
    bool running = pins[pin].use == PIN_PWM;
    stop_edges(pin);
    esp_prepare_for_sleep(ESP_PREPARE_PINS, hold_outputs);
    if (!(running ? change_pwm(channel, steps) : start_pwm(pin, channel, steps)))
    {
        return CORELY_E_IO;
    }
    pins[pin].use = PIN_PWM;
    pins[pin].duty = duty;
    stay_awake_while_dimmed();
    return CORELY_OK;
}

static bool start_adc(void)
{
    const adc_oneshot_unit_init_cfg_t unit = {.unit_id = ADC_UNIT_1};
    const adc_cali_curve_fitting_config_t curve = {
        .unit_id = ADC_UNIT_1,
        .atten = ADC_ATTEN_DB_12,
        .bitwidth = ADC_BITWIDTH_DEFAULT,
    };

    if ((calibration == NULL) &&
        (adc_cali_create_scheme_curve_fitting(&curve, &calibration) != ESP_OK))
    {
        calibration = NULL;
        return false;
    }
    if ((adc == NULL) && (adc_oneshot_new_unit(&unit, &adc) != ESP_OK))
    {
        adc = NULL;
        return false;
    }
    return true;
}

static bool sample(adc_channel_t channel, uint32_t *millivolts)
{
    const adc_oneshot_chan_cfg_t range = {
        .atten = ADC_ATTEN_DB_12,
        .bitwidth = ADC_BITWIDTH_DEFAULT,
    };
    uint32_t sum = 0U;

    if (adc_oneshot_config_channel(adc, channel, &range) != ESP_OK)
    {
        return false;
    }
    for (uint32_t i = 0U; i < ADC_SAMPLES; i++)
    {
        int value = 0;
        if ((adc_oneshot_get_calibrated_result(adc, calibration, channel, &value) != ESP_OK) ||
            (value < 0))
        {
            return false;
        }
        sum += (uint32_t)value;
    }
    *millivolts = (sum + (ADC_SAMPLES / 2U)) / ADC_SAMPLES;
    return true;
}

corely_status_t corely_gpio_millivolts(uint8_t pin, uint32_t *millivolts)
{
    adc_unit_t unit = ADC_UNIT_1;
    adc_channel_t channel = ADC_CHANNEL_0;

    if ((millivolts == NULL) || !is_usable(pin) ||
        (adc_oneshot_io_to_channel(pin, &unit, &channel) != ESP_OK) || (unit != ADC_UNIT_1))
    {
        return CORELY_E_INVALID;
    }
    stop_edges(pin);
    pins[pin].use = PIN_UNUSED;
    stay_awake_while_dimmed();
    (void)gpio_hold_dis((gpio_num_t)pin);
    return (start_adc() && sample(channel, millivolts)) ? CORELY_OK : CORELY_E_IO;
}
