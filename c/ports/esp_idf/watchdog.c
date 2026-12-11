#include "corely/port/watchdog.h"

#include <stdbool.h>
#include <stdint.h>

#include "corely/status.h"
#include "esp_err.h"
#include "esp_task_wdt.h"

#define NAME "corely"

static esp_task_wdt_user_handle_t user;
static bool started;

corely_status_t corely_watchdog_start(uint32_t timeout_ms)
{
    const esp_task_wdt_config_t config = {.timeout_ms = timeout_ms, .trigger_panic = true};

    if (timeout_ms == 0U)
    {
        return CORELY_E_INVALID;
    }
    if (started)
    {
        return CORELY_E_STATE;
    }
    esp_err_t error = esp_task_wdt_init(&config);
    if (error == ESP_OK)
    {
        error = esp_task_wdt_add_user(NAME, &user);
    }
    started = error == ESP_OK;
    return started ? CORELY_OK : CORELY_E_IO;
}

void corely_watchdog_feed(void)
{
    if (started)
    {
        (void)esp_task_wdt_reset_user(user);
    }
}
