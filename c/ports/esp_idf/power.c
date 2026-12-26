#include "corely/port/power.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "corely/crc.h"
#include "corely/esp/power.h"
#include "corely/status.h"
#include "driver/usb_serial_jtag.h"
#include "esp_attr.h"
#include "esp_core_dump.h"
#include "esp_err.h"
#include "esp_pm.h"
#include "esp_sleep.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "notes.h"
#include "return_address.h"
#include "sdkconfig.h"
#include "sleep.h"

#define US_PER_MS 1000ULL
#define FULL_MHZ CONFIG_ESP_DEFAULT_CPU_FREQ_MHZ
#define IDLE_MHZ CONFIG_XTAL_FREQ
#define PANIC_TEXT_BYTES 200U
#define FAULT "fault"

typedef struct
{
    bool asked;
    char reason[CORELY_POWER_REASON_MAX + 1U];
    uint32_t crc;
} note_t;

static RTC_NOINIT_ATTR note_t kept;
static char last_reason[CORELY_POWER_REASON_MAX + 1U];
static corely_reset_t last_reset = CORELY_RESET_OTHER;
static esp_core_dump_summary_t dump;
static esp_prepare_t preparations[ESP_PREPARE_COUNT];

static uint32_t note_crc(const note_t *note)
{
    return corely_crc32((const uint8_t *)note, offsetof(note_t, crc));
}

static void copy_reason(char out[CORELY_POWER_REASON_MAX + 1U], const char *reason)
{
    memset(out, 0, CORELY_POWER_REASON_MAX + 1U);
    memcpy(out, reason, strnlen(reason, CORELY_POWER_REASON_MAX));
}

void esp_note_restart(const char *reason)
{
    memset(&kept, 0, sizeof(kept));
    kept.asked = true;
    copy_reason(kept.reason, reason);
    kept.crc = note_crc(&kept);
}

static corely_reset_t find_reset(esp_reset_reason_t reason, bool asked)
{
    switch (reason)
    {
        case ESP_RST_POWERON:
            return CORELY_RESET_POWER_ON;
        case ESP_RST_BROWNOUT:
        case ESP_RST_PWR_GLITCH:
            return CORELY_RESET_BROWNOUT;
        case ESP_RST_PANIC:
        case ESP_RST_CPU_LOCKUP:
            return CORELY_RESET_PANIC;
        case ESP_RST_INT_WDT:
        case ESP_RST_TASK_WDT:
        case ESP_RST_WDT:
            return CORELY_RESET_WATCHDOG;
        case ESP_RST_DEEPSLEEP:
            return CORELY_RESET_DEEP_SLEEP;
        case ESP_RST_SW:
            return asked ? CORELY_RESET_RESTART : CORELY_RESET_OTHER;
        case ESP_RST_UNKNOWN:
        case ESP_RST_EXT:
        case ESP_RST_SDIO:
        case ESP_RST_USB:
        case ESP_RST_JTAG:
        case ESP_RST_EFUSE:
        default:
            return CORELY_RESET_OTHER;
    }
}

static void read_panic(char reason[CORELY_POWER_REASON_MAX + 1U])
{
    static char text[PANIC_TEXT_BYTES];
    bool told = esp_core_dump_get_panic_reason(text, sizeof(text)) == ESP_OK;

    text[PANIC_TEXT_BYTES - 1U] = '\0';
    copy_reason(reason, told ? text : FAULT);
}

void corely_esp_power_start(void)
{
    bool asked = (kept.crc == note_crc(&kept)) && kept.asked;

    last_reset = find_reset(esp_reset_reason(), asked);
    if (last_reset == CORELY_RESET_PANIC)
    {
        read_panic(last_reason);
    }
    else if (last_reset == CORELY_RESET_RESTART)
    {
        copy_reason(last_reason, kept.reason);
    }
    else
    {
        last_reason[0] = '\0';
    }
    memset(&kept, 0, sizeof(kept));
    kept.crc = ~note_crc(&kept);
}

corely_reset_t corely_power_reset(void)
{
    return last_reset;
}

const char *corely_power_reason(void)
{
    return last_reason;
}

uint32_t corely_power_woken_by(void)
{
    return (last_reset == CORELY_RESET_DEEP_SLEEP) ? (uint32_t)esp_sleep_get_gpio_wakeup_status()
                                                   : 0U;
}

static void add_frame(corely_crash_t *crash, uint32_t address)
{
    if ((crash->frame_count < CORELY_CRASH_FRAMES_MAX) && esp_is_return_address(address))
    {
        crash->frames[crash->frame_count] = address;
        crash->frame_count++;
    }
}

bool corely_power_crash(corely_crash_t *crash)
{
    if (esp_core_dump_get_summary(&dump) != ESP_OK)
    {
        return false;
    }
    memset(crash, 0, sizeof(*crash));
    memcpy(crash->task, dump.exc_task, strnlen(dump.exc_task, CORELY_CRASH_TASK_MAX));
    crash->address = dump.exc_pc;
    add_frame(crash, dump.ex_info.ra);
    for (size_t at = 0U; (at + sizeof(uint32_t)) <= dump.exc_bt_info.dump_size;
         at += sizeof(uint32_t))
    {
        uint32_t word = 0U;
        memcpy(&word, &dump.exc_bt_info.stackdump[at], sizeof(word));
        add_frame(crash, word);
    }
    return true;
}

void corely_power_forget_crash(void)
{
    (void)esp_core_dump_image_erase();
}

bool corely_power_usb(void)
{
    return usb_serial_jtag_is_connected();
}

void esp_prepare_for_sleep(esp_prepare_step_t step, esp_prepare_t prepare)
{
    preparations[step] = prepare;
}

static void prepare(esp_prepare_step_t step)
{
    if (preparations[step] != NULL)
    {
        preparations[step]();
    }
}

corely_status_t corely_power_doze(bool allowed)
{
    const esp_pm_config_t config = {
        .max_freq_mhz = FULL_MHZ,
        .min_freq_mhz = allowed ? IDLE_MHZ : FULL_MHZ,
        .light_sleep_enable = allowed,
    };

    if (allowed && (esp_sleep_enable_gpio_wakeup() != ESP_OK))
    {
        return CORELY_E_IO;
    }
    esp_err_t error = esp_pm_configure(&config);
    if (error == ESP_ERR_NOT_SUPPORTED)
    {
        return allowed ? CORELY_E_REFUSED : CORELY_OK;
    }
    return (error == ESP_OK) ? CORELY_OK : CORELY_E_IO;
}

void corely_power_sleep(const corely_sleep_t *sleep)
{
    prepare(ESP_PREPARE_BLUETOOTH);
    prepare(ESP_PREPARE_WIFI);
    vTaskPrioritySet(NULL, configMAX_PRIORITIES - 1U);
    prepare(ESP_PREPARE_PINS);
    (void)esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
    if (sleep->duration_ms != CORELY_POWER_FOREVER)
    {
        (void)esp_sleep_enable_timer_wakeup((uint64_t)sleep->duration_ms * US_PER_MS);
    }
    if (sleep->wake_on_low != 0U)
    {
        (void)esp_sleep_enable_gpio_wakeup_on_hp_periph_powerdown(sleep->wake_on_low,
                                                                  ESP_GPIO_WAKEUP_GPIO_LOW);
    }
    esp_deep_sleep_disable_rom_logging();
    esp_deep_sleep_start();
}

void corely_power_restart(const char *reason)
{
    esp_note_restart(reason);
    esp_restart();
}
