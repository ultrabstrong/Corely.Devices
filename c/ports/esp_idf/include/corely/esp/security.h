#ifndef CORELY_ESP_SECURITY_H
#define CORELY_ESP_SECURITY_H

#include <stddef.h>

#include "corely/status.h"

#define CORELY_ESP_SECURITY_MAX 120U

CORELY_MUST_CHECK corely_status_t corely_esp_security(char *out, size_t capacity);

#endif
