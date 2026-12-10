#ifndef CORELY_HOST_RAND_H
#define CORELY_HOST_RAND_H

#include <stdbool.h>
#include <stdint.h>

void corely_host_rand_reset(uint64_t seed);

void corely_host_rand_fail(bool fails);

#endif
