#ifndef CORELY_JSON_INTERNAL_H
#define CORELY_JSON_INTERNAL_H

#include <stddef.h>
#include <stdint.h>

size_t corely_json_utf8_length(const uint8_t *text, size_t remaining);

#endif
