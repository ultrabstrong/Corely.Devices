#ifndef CORELY_PICO_FILES_H
#define CORELY_PICO_FILES_H

#include <stddef.h>
#include <stdint.h>

#include "corely/status.h"

CORELY_MUST_CHECK corely_status_t pico_file_read(const char *path, uint8_t *out, size_t capacity,
                                                 size_t *length);

CORELY_MUST_CHECK corely_status_t pico_file_write(const char *path, const uint8_t *data,
                                                  size_t length);

CORELY_MUST_CHECK corely_status_t pico_file_remove(const char *path);

CORELY_MUST_CHECK corely_status_t pico_files_remove_all(const char *folder);

#endif
