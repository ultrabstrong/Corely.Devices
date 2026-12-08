#ifndef CORELY_TIME_H
#define CORELY_TIME_H

#include <stdbool.h>
#include <stdint.h>

uint32_t corely_ms_since(uint32_t now_ms, uint32_t then_ms);
bool corely_ms_elapsed(uint32_t now_ms, uint32_t start_ms, uint32_t duration_ms);

#endif
