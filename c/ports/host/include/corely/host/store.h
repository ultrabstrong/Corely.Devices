#ifndef CORELY_HOST_STORE_H
#define CORELY_HOST_STORE_H

#include <stdbool.h>
#include <stdint.h>

#define CORELY_HOST_STORE_RECORDS 16U

void corely_host_store_reset(void);

void corely_host_store_fail(bool fails);

void corely_host_store_fail_after(uint32_t changes);

uint32_t corely_host_store_writes(void);

#endif
