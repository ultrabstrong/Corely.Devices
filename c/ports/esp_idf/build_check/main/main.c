#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "corely/esp/i2c.h"
#include "corely/esp/power.h"
#include "corely/esp/records.h"
#include "corely/port/ble.h"
#include "corely/port/gpio.h"
#include "corely/port/i2c.h"
#include "corely/port/os.h"
#include "corely/port/power.h"
#include "corely/port/wifi.h"
#include "corely/status.h"

#define LIGHT_PIN 8U
#define BUTTON_PIN 9U
#define BATTERY_PIN 0U
#define DUTY 1000U
#define NETWORKS 8U
#define UP_MS 10000U
#define SLEEP_MS 5000U

static corely_wifi_network_t networks[NETWORKS];

static void on_wifi(void *context, const corely_wifi_event_t *event)
{
    (void)context;
    (void)printf("wifi signal %d with %u\n", (int)event->signal, (unsigned)event->count);
}

static void on_ble(void *context, const corely_ble_event_t *event)
{
    (void)context;
    (void)printf("ble signal %d\n", (int)event->signal);
}

static void on_button(void *context, uint8_t pin, bool high)
{
    (void)context;
    (void)pin;
    (void)high;
}

static void say(const char *name, corely_status_t status)
{
    (void)printf("%s %s\n", name, corely_status_name(status));
}

static void use_pins(void)
{
    const corely_gpio_input_t button = {
        .pin = BUTTON_PIN, .pull = CORELY_PULL_UP, .edge = on_button};
    const corely_esp_i2c_t bus = {.sda = 6U, .scl = 7U, .hertz = 100000U};
    uint32_t millivolts = 0U;

    say("button", corely_gpio_input(&button));
    say("light", corely_gpio_pwm(LIGHT_PIN, DUTY));
    say("battery", corely_gpio_millivolts(BATTERY_PIN, &millivolts));
    say("bus", corely_esp_i2c_start(&bus));
    say("recover", corely_i2c_recover());
    corely_i2c_release();
}

static void use_radios(void)
{
    const corely_wifi_config_t wifi = {.callback = on_wifi};
    const corely_ble_config_t ble = {.name = "build check", .callback = on_ble};

    say("wifi", corely_wifi_init(&wifi));
    say("scan", corely_wifi_scan(networks, NETWORKS));
    say("ble", corely_ble_init(&ble));
    say("advertise", corely_ble_advertise(0U));
}

void app_main(void)
{
    const corely_sleep_t sleep = {.duration_ms = SLEEP_MS, .wake_on_low = 1UL << 3U};

    corely_esp_power_start();
    (void)corely_esp_records_start();
    use_pins();
    use_radios();
    corely_os_delay_ms(UP_MS);
    say("doze", corely_power_doze(true));
    corely_power_sleep(&sleep);
}
