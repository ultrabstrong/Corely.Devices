#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "corely/pico/i2c.h"
#include "corely/pico/os.h"
#include "corely/port/gpio.h"
#include "corely/port/i2c.h"
#include "corely/port/os.h"
#include "corely/port/rand.h"
#include "corely/port/watchdog.h"
#include "corely/status.h"
#include "pico/stdlib.h"

#define STACK_BYTES 4096U
#define PERIOD_MS 1000U
#define WATCHDOG_MS 8000U
#define BATTERY_PIN 26U

static corely_os_task_t task;
static uint64_t stack[STACK_BYTES / sizeof(uint64_t)];
static corely_os_timer_t timer;
static uint32_t missed;

static void report(void *argument)
{
    uint8_t bytes[4] = {0};
    uint32_t millivolts = 0U;
    corely_status_t random = corely_rand_fill(bytes, sizeof(bytes));
    corely_status_t adc = corely_gpio_millivolts(BATTERY_PIN, &millivolts);
    corely_status_t recovered = corely_i2c_recover();

    (void)argument;
    corely_watchdog_feed();
    printf("%lu ms, random %s %02x%02x%02x%02x, adc %s %lu mV, bus %s, missed %lu\n",
           (unsigned long)corely_now_ms(), corely_status_name(random), bytes[0], bytes[1], bytes[2],
           bytes[3], corely_status_name(adc), (unsigned long)millivolts,
           corely_status_name(recovered), (unsigned long)missed);
}

static void wake(void *argument)
{
    (void)argument;
    if (corely_os_task_wake(&task) != CORELY_OK)
    {
        missed++;
    }
}

int main(void)
{
    const corely_pico_i2c_t bus = {.sda = 4U, .scl = 5U, .hertz = 100000U};
    const corely_os_task_config_t config = {.name = "report",
                                            .priority = 2U,
                                            .stack = (uint8_t *)stack,
                                            .stack_bytes = sizeof(stack),
                                            .entry = report};

    stdio_init_all();
    if ((corely_pico_i2c_start(&bus) == CORELY_OK) &&
        (corely_os_task_start(&task, &config) == CORELY_OK) &&
        (corely_os_timer_init(&timer, wake, NULL) == CORELY_OK) &&
        (corely_os_timer_start(&timer, PERIOD_MS, PERIOD_MS) == CORELY_OK) &&
        (corely_watchdog_start(WATCHDOG_MS) == CORELY_OK))
    {
        corely_pico_os_run();
    }
    return 1;
}
