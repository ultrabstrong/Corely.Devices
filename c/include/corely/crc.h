#ifndef CORELY_CRC_H
#define CORELY_CRC_H

#include <stddef.h>
#include <stdint.h>

uint16_t corely_crc16(const uint8_t *data, size_t length);

uint32_t corely_crc32(const uint8_t *data, size_t length);

#endif
