#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "corely/pico/i2c.h"
#include "corely/pico/os.h"
#include "corely/pico/power.h"
#include "corely/pico/radio.h"
#include "corely/port/device.h"
#include "corely/port/flash.h"
#include "corely/port/gpio.h"
#include "corely/port/i2c.h"
#include "corely/port/os.h"
#include "corely/port/power.h"
#include "corely/port/rand.h"
#include "corely/port/store.h"
#include "corely/port/watchdog.h"
#include "corely/port/wifi.h"
#include "corely/ring.h"
#include "corely/status.h"
#include "hardware/gpio.h"
#include "hardware/pwm.h"
#include "pico/stdlib.h"

#define STACK_BYTES 4096U
#define PERIOD_MS 1000U
#define WATCHDOG_MS 8000U
#define BATTERY_PIN 26U
#define NETWORKS 8U
#define STAGES 24U
#define WAKE_PIN 22U
#define UP_MS 2500U
#define SLEEP_MS 5000U

static corely_os_task_t task;
static uint64_t stack[STACK_BYTES / sizeof(uint64_t)];
static corely_os_timer_t timer;
static uint32_t missed;
static bool begun;
static uint32_t CORELY_PICO_KEPT(kept_count);
static corely_wifi_network_t networks[NETWORKS];

static void on_wifi(void *context, const corely_wifi_event_t *event)
{
    (void)context;
    printf("wifi signal %d with %u\n", (int)event->signal, (unsigned)event->count);
    for (size_t i = 0U; (event->signal == CORELY_WIFI_SCANNED) && (i < event->count); i++)
    {
        printf("  network of %u letters, %d dBm, %s\n", (unsigned)networks[i].length,
               networks[i].rssi, networks[i].open ? "open" : "locked");
    }
}

static void check_flash(void)
{
    static corely_ring_t ring;
    corely_ring_config_t config = {.record_bytes = 32U, .boot = 1U};
    uint8_t payload[CORELY_RING_PAYLOAD_MAX] = {0};
    uint8_t seed[CORELY_DEVICE_SEED_BYTES] = {0};
    uint8_t mac[CORELY_DEVICE_MAC_BYTES] = {0};
    uint32_t boots = 0U;
    size_t length = 0U;

    corely_status_t got = corely_store_get("boots", (uint8_t *)&boots, sizeof(boots), &length);
    boots++;
    corely_status_t set = corely_store_set("boots", (const uint8_t *)&boots, sizeof(boots));
    corely_status_t gone = corely_store_erase("missing");
    corely_status_t seeded = corely_device_seed(seed);
    corely_status_t mac_status = corely_device_mac(mac);
    corely_status_t status = corely_flash_open("held", &config.flash, &config.sectors);
    status = (status == CORELY_OK) ? corely_ring_open(&ring, &config) : status;
    status = (status == CORELY_OK) ? corely_ring_append(&ring, payload) : status;
    printf("boot %lu: get %s, set %s, erase %s, seed %s starting %02x, mac %s, ring %s at %lu, "
           "heap low %lu\n",
           (unsigned long)boots, corely_status_name(got), corely_status_name(set),
           corely_status_name(gone), corely_status_name(seeded), seed[0],
           corely_status_name(mac_status), corely_status_name(status), (unsigned long)ring.next,
           (unsigned long)corely_device_heap_low());
}

static void show_power(void)
{
    static const char *const names[] = {"power_on",   "brownout", "panic", "watchdog",
                                        "deep_sleep", "restart",  "other"};
    corely_crash_t crash;

    printf("reset %s, reason '%s', woken by %08lx, usb %d, kept %lu\n", names[corely_power_reset()],
           corely_power_reason(), (unsigned long)corely_power_woken_by(), (int)corely_power_usb(),
           (unsigned long)kept_count);
    if (corely_power_crash(&crash))
    {
        printf("  crash in %s at %08lx, %u frames, first %08lx\n", crash.task,
               (unsigned long)crash.address, (unsigned)crash.frame_count,
               (unsigned long)crash.frames[0]);
        corely_power_forget_crash();
    }
    kept_count++;
}

static void end_stage(uint32_t stage)
{
    const corely_sleep_t sleep = {.duration_ms = SLEEP_MS};
    volatile uint32_t *const nowhere = (volatile uint32_t *)0xF0000000U;

    switch (stage % STAGES)
    {
        case 0U:
            corely_power_restart("asked to");
            break;
        case 1U:
            *nowhere = 1U;
            break;
        case 2U:
            panic("on purpose");
            break;
        case 3U:
        case 4U:
            corely_power_sleep(&sleep);
            break;
        case 5U:
            gpio_init(WAKE_PIN);
            gpio_pull_down(WAKE_PIN);
            gpio_put(WAKE_PIN, false);
            gpio_set_dir(WAKE_PIN, true);
            corely_power_sleep(
                &(corely_sleep_t){.duration_ms = 4U * SLEEP_MS, .wake_on_low = 1UL << WAKE_PIN});
            break;
        case 6U:
            gpio_init(WAKE_PIN);
            gpio_pull_up(WAKE_PIN);
            sleep_ms(1U);
            corely_power_sleep(
                &(corely_sleep_t){.duration_ms = SLEEP_MS, .wake_on_low = 1UL << WAKE_PIN});
            break;
        case 7U:
            for (;;)
            {
                tight_loop_contents();
            }
        default:
            gpio_init(WAKE_PIN);
            gpio_set_function(WAKE_PIN, GPIO_FUNC_PWM);
            gpio_set_input_enabled(WAKE_PIN, true);
            pwm_set_wrap(pwm_gpio_to_slice_num(WAKE_PIN), 15000U + (stage * 1777U));
            pwm_set_gpio_level(WAKE_PIN, 400U);
            pwm_set_output_polarity(pwm_gpio_to_slice_num(WAKE_PIN), true, true);
            pwm_set_enabled(pwm_gpio_to_slice_num(WAKE_PIN), true);
            corely_power_sleep(
                &(corely_sleep_t){.duration_ms = SLEEP_MS, .wake_on_low = 1UL << WAKE_PIN});
            break;
    }
}

static void begin(void)
{
    const corely_wifi_config_t wifi = {.callback = on_wifi};
    corely_status_t radio = corely_pico_radio_start();
    corely_status_t station = corely_wifi_init(&wifi);
    corely_status_t scan = corely_wifi_scan(networks, NETWORKS);

    printf("radio %s, wifi %s, scan %s\n", corely_status_name(radio), corely_status_name(station),
           corely_status_name(scan));
    check_flash();
    show_power();
    begun = true;
}

static void report(void *argument)
{
    if (!begun)
    {
        begin();
    }
    uint8_t bytes[4] = {0};
    uint32_t millivolts = 0U;
    corely_status_t random = corely_rand_fill(bytes, sizeof(bytes));
    corely_status_t adc = corely_gpio_millivolts(BATTERY_PIN, &millivolts);
    corely_status_t recovered = corely_i2c_recover();

    (void)argument;
    corely_watchdog_feed();
    if (corely_now_ms() > UP_MS)
    {
        end_stage(kept_count);
    }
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
