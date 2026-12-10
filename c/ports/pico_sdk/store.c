#include "corely/port/store.h"

#include <stddef.h>
#include <stdint.h>

#include "corely/fmt.h"
#include "corely/status.h"
#include "files.h"

#define FOLDER "/store"
#define PATH_BYTES (sizeof(FOLDER) + 1U + CORELY_STORE_KEY_MAX)

static corely_status_t path_of(const char *key, char path[PATH_BYTES])
{
    size_t length = 0U;

    if ((key == NULL) || (key[0] == '\0') ||
        (corely_fmt(path, PATH_BYTES, &length, FOLDER "/%s", key) != CORELY_OK))
    {
        return CORELY_E_INVALID;
    }
    return CORELY_OK;
}

corely_status_t corely_store_get(const char *key, uint8_t *out, size_t capacity, size_t *length)
{
    char path[PATH_BYTES];

    if ((path_of(key, path) != CORELY_OK) || (out == NULL) || (length == NULL))
    {
        return CORELY_E_INVALID;
    }
    return pico_file_read(path, out, capacity, length);
}

corely_status_t corely_store_set(const char *key, const uint8_t *value, size_t length)
{
    char path[PATH_BYTES];

    if ((path_of(key, path) != CORELY_OK) || (value == NULL))
    {
        return CORELY_E_INVALID;
    }
    if (length > CORELY_STORE_VALUE_MAX)
    {
        return CORELY_E_TOO_LARGE;
    }
    return pico_file_write(path, value, length);
}

corely_status_t corely_store_erase(const char *key)
{
    char path[PATH_BYTES];

    if (path_of(key, path) != CORELY_OK)
    {
        return CORELY_E_INVALID;
    }
    corely_status_t status = pico_file_remove(path);
    return (status == CORELY_E_NOT_FOUND) ? CORELY_OK : status;
}

corely_status_t corely_store_erase_all(void)
{
    return pico_files_remove_all(FOLDER);
}
