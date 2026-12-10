#ifndef CORELY_HOST_OTA_H
#define CORELY_HOST_OTA_H

#include <stdbool.h>
#include <stdint.h>

#define CORELY_HOST_OTA_SLOT_BYTES 8192U

void corely_host_ota_reset(void);

void corely_host_ota_fail(bool fails);

void corely_host_ota_restart(void);

uint32_t corely_host_ota_running(void);

#endif
