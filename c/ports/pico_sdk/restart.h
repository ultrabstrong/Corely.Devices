#ifndef CORELY_PICO_RESTART_H
#define CORELY_PICO_RESTART_H

#include <stdint.h>

_Noreturn void pico_restart_into(uint32_t address, const char *reason);

#endif
