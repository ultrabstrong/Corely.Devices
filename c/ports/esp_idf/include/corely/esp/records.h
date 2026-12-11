#ifndef CORELY_ESP_RECORDS_H
#define CORELY_ESP_RECORDS_H

typedef enum
{
    CORELY_ESP_RECORDS_KEPT,
    CORELY_ESP_RECORDS_LOST,
    CORELY_ESP_RECORDS_TOO_NEW,
    CORELY_ESP_RECORDS_BROKEN
} corely_esp_records_t;

corely_esp_records_t corely_esp_records_start(void);

#endif
