#ifndef ESP_SLEEP_PREPARATION_H
#define ESP_SLEEP_PREPARATION_H

typedef void (*esp_prepare_t)(void);

typedef enum
{
    ESP_PREPARE_BLUETOOTH,
    ESP_PREPARE_WIFI,
    ESP_PREPARE_PINS,
    ESP_PREPARE_COUNT
} esp_prepare_step_t;

void esp_prepare_for_sleep(esp_prepare_step_t step, esp_prepare_t prepare);

#endif
