#ifndef CORELY_EMULATOR_H
#define CORELY_EMULATOR_H

#include <stdbool.h>
#include <stdint.h>

#define CORELY_EMULATOR_SSID "emulator"

void corely_emulator_pin(uint8_t pin, bool high);

void corely_emulator_millivolts(uint32_t millivolts);

#endif
