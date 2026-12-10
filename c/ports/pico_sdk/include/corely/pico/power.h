#ifndef CORELY_PICO_POWER_H
#define CORELY_PICO_POWER_H

#define CORELY_PICO_KEPT(name) __attribute__((section(".persistent_data." #name))) name

#endif
