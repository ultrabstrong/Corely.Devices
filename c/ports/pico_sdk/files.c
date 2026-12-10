#include "files.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "corely/fmt.h"
#include "corely/status.h"
#include "hardware/flash.h"
#include "lfs.h"
#include "partition.h"
#include "pico/mutex.h"

#define PARTITION "store"
#define FOLDER "/store"
#define CACHE_BYTES FLASH_PAGE_SIZE
#define LOOKAHEAD_BYTES 16U
#define WEAR_CYCLES 500
#define PATH_BYTES 48U

auto_init_mutex(lock);

static pico_partition_t *partition;
static lfs_t files;
static bool mounted;
static uint8_t read_cache[CACHE_BYTES];
static uint8_t program_cache[CACHE_BYTES];
static uint8_t lookahead[LOOKAHEAD_BYTES];
static uint8_t file_cache[CACHE_BYTES];

static uint32_t place(const struct lfs_config *config, lfs_block_t block, lfs_off_t offset)
{
    return ((uint32_t)block * config->block_size) + (uint32_t)offset;
}

static int read(const struct lfs_config *config, lfs_block_t block, lfs_off_t offset, void *buffer,
                lfs_size_t size)
{
    const uint8_t *bytes = NULL;

    if (pico_partition_view(partition, place(config, block, offset), &bytes, size) != CORELY_OK)
    {
        return LFS_ERR_IO;
    }
    memcpy(buffer, bytes, size);
    return LFS_ERR_OK;
}

static int program(const struct lfs_config *config, lfs_block_t block, lfs_off_t offset,
                   const void *buffer, lfs_size_t size)
{
    corely_status_t status = pico_partition_write(partition, place(config, block, offset),
                                                  (const uint8_t *)buffer, size);

    return (status == CORELY_OK) ? LFS_ERR_OK : LFS_ERR_IO;
}

static int erase(const struct lfs_config *config, lfs_block_t block)
{
    return (pico_partition_erase(partition, place(config, block, 0U)) == CORELY_OK) ? LFS_ERR_OK
                                                                                    : LFS_ERR_IO;
}

static int sync(const struct lfs_config *config)
{
    (void)config;
    return LFS_ERR_OK;
}

static struct lfs_config config = {
    .read = read,
    .prog = program,
    .erase = erase,
    .sync = sync,
    .read_size = 1U,
    .prog_size = FLASH_PAGE_SIZE,
    .block_size = FLASH_SECTOR_SIZE,
    .block_cycles = WEAR_CYCLES,
    .cache_size = CACHE_BYTES,
    .lookahead_size = LOOKAHEAD_BYTES,
    .read_buffer = read_cache,
    .prog_buffer = program_cache,
    .lookahead_buffer = lookahead,
};

static corely_status_t outcome(int result)
{
    switch (result)
    {
        case LFS_ERR_OK:
            return CORELY_OK;
        case LFS_ERR_NOENT:
            return CORELY_E_NOT_FOUND;
        case LFS_ERR_NOSPC:
            return CORELY_E_FULL;
        case LFS_ERR_NAMETOOLONG:
            return CORELY_E_INVALID;
        default:
            return CORELY_E_IO;
    }
}

static corely_status_t mount(void)
{
    if (mounted)
    {
        return CORELY_OK;
    }
    partition = pico_partition_find(PARTITION);
    if (partition == NULL)
    {
        return CORELY_E_NOT_FOUND;
    }
    config.block_count = partition->sectors;
    int result = lfs_mount(&files, &config);
    if (result == LFS_ERR_CORRUPT)
    {
        result = lfs_format(&files, &config);
        result = (result == LFS_ERR_OK) ? lfs_mount(&files, &config) : result;
    }
    if (result == LFS_ERR_OK)
    {
        result = lfs_mkdir(&files, FOLDER);
        result = (result == LFS_ERR_EXIST) ? LFS_ERR_OK : result;
    }
    mounted = result == LFS_ERR_OK;
    return outcome(result);
}

static int open(lfs_file_t *file, const char *path, int flags)
{
    static const struct lfs_file_config file_config = {.buffer = file_cache};

    return lfs_file_opencfg(&files, file, path, flags, &file_config);
}

static corely_status_t read_file(const char *path, uint8_t *out, size_t capacity, size_t *length)
{
    lfs_file_t file;
    corely_status_t status = outcome(open(&file, path, LFS_O_RDONLY));

    if (status != CORELY_OK)
    {
        return status;
    }
    lfs_soff_t size = lfs_file_size(&files, &file);
    if (size < 0)
    {
        status = CORELY_E_IO;
    }
    else
    {
        *length = (size_t)size;
        status = (*length > capacity) ? CORELY_E_TOO_LARGE : CORELY_OK;
    }
    if ((status == CORELY_OK) &&
        (lfs_file_read(&files, &file, out, (lfs_size_t)size) != (lfs_ssize_t)size))
    {
        status = CORELY_E_IO;
    }
    int closed = lfs_file_close(&files, &file);
    return (status == CORELY_OK) ? outcome(closed) : status;
}

static corely_status_t write_file(const char *path, const uint8_t *data, size_t length)
{
    lfs_file_t file;
    corely_status_t status =
        outcome(open(&file, path, (int)LFS_O_WRONLY | (int)LFS_O_CREAT | (int)LFS_O_TRUNC));

    if (status != CORELY_OK)
    {
        return status;
    }
    lfs_ssize_t written = lfs_file_write(&files, &file, data, (lfs_size_t)length);
    int closed = lfs_file_close(&files, &file);
    if (written < 0)
    {
        return outcome((int)written);
    }
    return outcome(closed);
}

static corely_status_t first_in(const char *folder, char *path, bool *found)
{
    lfs_dir_t directory;
    struct lfs_info info;
    size_t length = 0U;
    corely_status_t status = outcome(lfs_dir_open(&files, &directory, folder));

    if (status != CORELY_OK)
    {
        return status;
    }
    *found = false;
    int result = lfs_dir_read(&files, &directory, &info);
    while ((result > 0) && !*found)
    {
        if (info.type == (uint8_t)LFS_TYPE_REG)
        {
            *found = true;
            status = corely_fmt(path, PATH_BYTES, &length, "%s/%s", folder, info.name);
        }
        else
        {
            result = lfs_dir_read(&files, &directory, &info);
        }
    }
    int closed = lfs_dir_close(&files, &directory);
    if (result < 0)
    {
        return outcome(result);
    }
    return (status == CORELY_OK) ? outcome(closed) : status;
}

static corely_status_t remove_all(const char *folder)
{
    char path[PATH_BYTES];
    bool found = true;
    corely_status_t status = CORELY_OK;

    while ((status == CORELY_OK) && found)
    {
        status = first_in(folder, path, &found);
        if ((status == CORELY_OK) && found)
        {
            status = outcome(lfs_remove(&files, path));
        }
    }
    return status;
}

corely_status_t pico_file_read(const char *path, uint8_t *out, size_t capacity, size_t *length)
{
    mutex_enter_blocking(&lock);
    corely_status_t status = mount();
    if (status == CORELY_OK)
    {
        status = read_file(path, out, capacity, length);
    }
    mutex_exit(&lock);
    return status;
}

corely_status_t pico_file_write(const char *path, const uint8_t *data, size_t length)
{
    mutex_enter_blocking(&lock);
    corely_status_t status = mount();
    if (status == CORELY_OK)
    {
        status = write_file(path, data, length);
    }
    mutex_exit(&lock);
    return status;
}

corely_status_t pico_file_remove(const char *path)
{
    mutex_enter_blocking(&lock);
    corely_status_t status = mount();
    if (status == CORELY_OK)
    {
        status = outcome(lfs_remove(&files, path));
    }
    mutex_exit(&lock);
    return status;
}

corely_status_t pico_files_remove_all(const char *folder)
{
    mutex_enter_blocking(&lock);
    corely_status_t status = mount();
    if (status == CORELY_OK)
    {
        status = remove_all(folder);
    }
    mutex_exit(&lock);
    return status;
}
