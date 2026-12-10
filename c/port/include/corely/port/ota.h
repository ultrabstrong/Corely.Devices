#ifndef CORELY_PORT_OTA_H
#define CORELY_PORT_OTA_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "corely/status.h"

uint32_t corely_ota_slot_bytes(void);

CORELY_MUST_CHECK corely_status_t corely_ota_begin(uint32_t image_bytes);

CORELY_MUST_CHECK corely_status_t corely_ota_write(const uint8_t *data, size_t length);

CORELY_MUST_CHECK corely_status_t corely_ota_read(uint32_t offset, uint8_t *out, size_t length);

CORELY_MUST_CHECK corely_status_t corely_ota_finish(void);

CORELY_MUST_CHECK corely_status_t corely_ota_try(const char *reason);

bool corely_ota_on_trial(void);

CORELY_MUST_CHECK corely_status_t corely_ota_confirm(void);

void corely_ota_roll_back(const char *reason);

#endif
