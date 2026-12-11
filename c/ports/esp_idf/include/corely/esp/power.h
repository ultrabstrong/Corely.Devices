#ifndef CORELY_ESP_POWER_H
#define CORELY_ESP_POWER_H

#include "esp_attr.h"

#define CORELY_ESP_KEPT(name) RTC_NOINIT_ATTR name

void corely_esp_power_start(void);

#endif
