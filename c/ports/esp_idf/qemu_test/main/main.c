#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "corely/esp/power.h"
#include "corely/esp/records.h"
#include "corely/port/device.h"
#include "corely/port/os.h"
#include "corely/port/ota.h"
#include "corely/port/power.h"
#include "corely/port/store.h"
#include "corely/port/watchdog.h"
#include "corely/status.h"
#include "esp_ota_ops.h"
#include "esp_partition.h"
#include "port_tests.h"

#define LINE_BYTES 64U
#define CHUNK_BYTES 1024U
#define IMAGE_BYTES (1024U * 1024U)
#define BAD_AT 100000U
#define WATCHDOG_MS 2000U
#define FEEDS 40U
#define FEED_MS 100U
#define FACTORY_BYTES 25U
#define COUNTER "counter"

typedef struct
{
    uint32_t magic;
    uint32_t boots;
} kept_t;

#define KEPT_MAGIC 0xC04E17U

static CORELY_ESP_KEPT(kept_t kept);

typedef struct
{
    const char *name;
    void (*run)(void);
} command_t;

static const char *const resets[] = {"power_on",   "brownout", "panic", "watchdog",
                                     "deep_sleep", "restart",  "other"};

static void unit(void)
{
    printf("unit %d\n", run_port_tests());
}

static void restart(void)
{
    corely_power_restart("asked to");
}

static void abort_now(void)
{
    abort();
}

static void fault(void)
{
    *(volatile uint32_t *)0U = 1U;
}

static void hang(void)
{
    printf("watchdog %s\n", corely_status_name(corely_watchdog_start(WATCHDOG_MS)));
    for (uint32_t i = 0U; i < FEEDS; i++)
    {
        corely_watchdog_feed();
        corely_os_delay_ms(FEED_MS);
    }
    printf("fed\n");
    for (;;)
    {
        corely_os_delay_ms(FEED_MS);
    }
}

static void sleep(void)
{
    const corely_sleep_t nap = {.duration_ms = 1000U};

    corely_power_sleep(&nap);
}

static void crash(void)
{
    corely_crash_t found = {0};

    if (!corely_power_crash(&found))
    {
        printf("crash none\n");
        return;
    }
    printf("crash task=%s at=0x%08x frames=%u", found.task, (unsigned)found.address,
           found.frame_count);
    for (uint8_t i = 0U; i < found.frame_count; i++)
    {
        printf(" 0x%08x", (unsigned)found.frames[i]);
    }
    printf("\n");
}

static void forget(void)
{
    corely_power_forget_crash();
    printf("forgot\n");
}

static void count(void)
{
    uint32_t value = 0U;
    size_t length = 0U;

    corely_status_t status = corely_store_get(COUNTER, (uint8_t *)&value, sizeof(value), &length);
    if (status == CORELY_E_NOT_FOUND)
    {
        value = 0U;
    }
    value++;
    status = corely_store_set(COUNTER, (const uint8_t *)&value, sizeof(value));
    printf("count %u %s\n", (unsigned)value, corely_status_name(status));
}

static void print_hex(const char *name, const uint8_t *bytes, size_t length)
{
    printf("%s ", name);
    for (size_t i = 0U; i < length; i++)
    {
        printf("%02x", bytes[i]);
    }
    printf("\n");
}

static void seed(void)
{
    uint8_t bytes[CORELY_DEVICE_SEED_BYTES];

    if (corely_device_seed(bytes) == CORELY_OK)
    {
        print_hex("seed", bytes, sizeof(bytes));
    }
}

static void factory(void)
{
    uint8_t bytes[FACTORY_BYTES] = {0};
    corely_status_t status = corely_device_factory(bytes, sizeof(bytes));

    if (status == CORELY_OK)
    {
        print_hex("factory", bytes, sizeof(bytes));
    }
    else
    {
        printf("factory %s\n", corely_status_name(status));
    }
}

static corely_status_t copy_image(bool damaged)
{
    static uint8_t chunk[CHUNK_BYTES];
    const esp_partition_t *running = esp_ota_get_running_partition();
    corely_status_t status = corely_ota_begin(IMAGE_BYTES);

    for (uint32_t at = 0U; (status == CORELY_OK) && (at < IMAGE_BYTES); at += CHUNK_BYTES)
    {
        status = (esp_partition_read(running, at, chunk, sizeof(chunk)) == ESP_OK) ? CORELY_OK
                                                                                   : CORELY_E_IO;
        if (damaged && (at <= BAD_AT) && (BAD_AT < (at + CHUNK_BYTES)))
        {
            chunk[BAD_AT - at] ^= 1U;
        }
        if (status == CORELY_OK)
        {
            status = corely_ota_write(chunk, sizeof(chunk));
        }
    }
    return (status == CORELY_OK) ? corely_ota_finish() : status;
}

static void update(void)
{
    corely_status_t status = copy_image(false);

    if (status == CORELY_OK)
    {
        status = corely_ota_try("updated");
    }
    printf("update %s\n", corely_status_name(status));
}

static void damaged(void)
{
    printf("damaged %s\n", corely_status_name(copy_image(true)));
    printf("try %s\n", corely_status_name(corely_ota_try("damaged")));
}

static void confirm(void)
{
    printf("confirm %s\n", corely_status_name(corely_ota_confirm()));
}

static void back(void)
{
    corely_ota_roll_back("the trial failed");
    printf("stayed\n");
}

static const command_t commands[] = {
    {"unit", unit},       {"restart", restart}, {"abort", abort_now}, {"fault", fault},
    {"hang", hang},       {"sleep", sleep},     {"crash", crash},     {"forget", forget},
    {"count", count},     {"seed", seed},       {"factory", factory}, {"update", update},
    {"damaged", damaged}, {"confirm", confirm}, {"back", back},
};

static void read_line(char line[LINE_BYTES])
{
    size_t length = 0U;

    for (;;)
    {
        int letter = fgetc(stdin);
        if (letter == EOF)
        {
            clearerr(stdin);
            corely_os_delay_ms(1U);
        }
        else if ((letter == '\n') || (letter == '\r'))
        {
            line[length] = '\0';
            return;
        }
        else if (length < (LINE_BYTES - 1U))
        {
            line[length] = (char)letter;
            length++;
        }
    }
}

static void run(const char *line)
{
    for (size_t i = 0U; i < (sizeof(commands) / sizeof(commands[0])); i++)
    {
        if (strcmp(line, commands[i].name) == 0)
        {
            commands[i].run();
        }
    }
}

static uint32_t count_boot(void)
{
    if (kept.magic != KEPT_MAGIC)
    {
        kept.magic = KEPT_MAGIC;
        kept.boots = 0U;
    }
    kept.boots++;
    return kept.boots;
}

void app_main(void)
{
    char line[LINE_BYTES];

    corely_esp_power_start();
    corely_esp_records_t records = corely_esp_records_start();

    setvbuf(stdout, NULL, _IONBF, 0U);
    printf("boot slot=%s reset=%s reason=\"%s\" trial=%d records=%d kept=%u woken=%u\n",
           esp_ota_get_running_partition()->label, resets[corely_power_reset()],
           corely_power_reason(), corely_ota_on_trial(), (int)records, (unsigned)count_boot(),
           (unsigned)corely_power_woken_by());
    for (;;)
    {
        read_line(line);
        run(line);
    }
}
