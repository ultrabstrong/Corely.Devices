#ifndef CORELY_HOST_FLASH_H
#define CORELY_HOST_FLASH_H

#include <stdbool.h>
#include <stdint.h>

#define CORELY_HOST_FLASH_PARTITIONS 4U
#define CORELY_HOST_FLASH_SECTORS 8U

void corely_host_flash_reset(void);

void corely_host_flash_fail(bool fails);

uint32_t corely_host_flash_erases(void);

#endif
