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
#include "esp_efuse.h"
#include "esp_efuse_table.h"
#include "esp_flash_encrypt.h"
#include "esp_ota_ops.h"
#include "esp_partition.h"
#include "esp_secure_boot.h"
#include "network.h"
#include "port_tests.h"

#define LINE_BYTES 160U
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
    void (*run)(const char *argument);
} command_t;

static const char *const resets[] = {"power_on",   "brownout", "panic", "watchdog",
                                     "deep_sleep", "restart",  "other"};

static void unit(const char *argument)
{
    (void)argument;
    printf("unit %d\n", run_port_tests());
}

static void restart(const char *argument)
{
    (void)argument;
    corely_power_restart("asked to");
}

static void abort_now(const char *argument)
{
    (void)argument;
    abort();
}

static void fault(const char *argument)
{
    (void)argument;
    *(volatile uint32_t *)0U = 1U;
}

static void hang(const char *argument)
{
    (void)argument;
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

static void sleep(const char *argument)
{
    const corely_sleep_t nap = {.duration_ms = 1000U};

    (void)argument;

    corely_power_sleep(&nap);
}

static void crash(const char *argument)
{
    corely_crash_t found = {0};

    (void)argument;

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

static void forget(const char *argument)
{
    (void)argument;
    corely_power_forget_crash();
    printf("forgot\n");
}

static void count(const char *argument)
{
    uint32_t value = 0U;
    size_t length = 0U;

    (void)argument;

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

static void seed(const char *argument)
{
    uint8_t bytes[CORELY_DEVICE_SEED_BYTES];

    (void)argument;

    corely_status_t status = corely_device_seed(bytes);
    if (status == CORELY_OK)
    {
        print_hex("seed", bytes, sizeof(bytes));
    }
    else
    {
        printf("seed %s\n", corely_status_name(status));
    }
}

static void factory(const char *argument)
{
    uint8_t bytes[FACTORY_BYTES] = {0};
    corely_status_t status = corely_device_factory(bytes, sizeof(bytes));

    (void)argument;

    if (status == CORELY_OK)
    {
        print_hex("factory", bytes, sizeof(bytes));
    }
    else
    {
        printf("factory %s\n", corely_status_name(status));
    }
}

static void security(const char *argument)
{
    (void)argument;
    printf("security boot=%d release=%d download=%d fixed=%d keys=", esp_secure_boot_enabled(),
           esp_get_flash_encryption_mode() == ESP_FLASH_ENC_MODE_RELEASE,
           esp_efuse_read_field_bit(ESP_EFUSE_ENABLE_SECURITY_DOWNLOAD),
           esp_efuse_read_field_bit(ESP_EFUSE_WR_DIS_RD_DIS));
    for (int block = EFUSE_BLK_KEY0; block < EFUSE_BLK_KEY_MAX; block++)
    {
        printf("%d%s,", (int)esp_efuse_get_key_purpose((esp_efuse_block_t)block),
               esp_efuse_get_key_dis_read((esp_efuse_block_t)block) ? "hidden" : "");
    }
    printf("\n");
}

static void key(const char *argument)
{
    uint8_t bytes[CORELY_DEVICE_SEED_BYTES] = {0};

    (void)argument;
    (void)esp_efuse_read_block(EFUSE_BLK_KEY4, bytes, 0U, sizeof(bytes) * 8U);
    print_hex("key", bytes, sizeof(bytes));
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

static void update(const char *argument)
{
    corely_status_t status = copy_image(false);

    (void)argument;

    if (status == CORELY_OK)
    {
        status = corely_ota_try("updated");
    }
    printf("update %s\n", corely_status_name(status));
}

static void damaged(const char *argument)
{
    (void)argument;
    printf("damaged %s\n", corely_status_name(copy_image(true)));
    printf("try %s\n", corely_status_name(corely_ota_try("damaged")));
}

static void confirm(const char *argument)
{
    (void)argument;
    printf("confirm %s\n", corely_status_name(corely_ota_confirm()));
}

static void back(const char *argument)
{
    (void)argument;
    corely_ota_roll_back("the trial failed");
    printf("stayed\n");
}

static const command_t commands[] = {
    {"net", network_start},
    {"heap", network_heap},
    {"time", network_time},
    {"get", network_get},
    {"public", network_public},
    {"post", network_post},
    {"sink", network_sink},
    {"together", network_together},
    {"install", network_install},
    {"key", key},
    {"security", security},
    {"unit", unit},
    {"restart", restart},
    {"abort", abort_now},
    {"fault", fault},
    {"hang", hang},
    {"sleep", sleep},
    {"crash", crash},
    {"forget", forget},
    {"count", count},
    {"seed", seed},
    {"factory", factory},
    {"update", update},
    {"damaged", damaged},
    {"confirm", confirm},
    {"back", back},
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

static void run(char *line)
{
    char *space = strchr(line, ' ');
    const char *argument = "";

    if (space != NULL)
    {
        *space = '\0';
        argument = &space[1];
    }
    for (size_t i = 0U; i < (sizeof(commands) / sizeof(commands[0])); i++)
    {
        if (strcmp(line, commands[i].name) == 0)
        {
            commands[i].run(argument);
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
