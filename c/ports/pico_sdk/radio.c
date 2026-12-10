#include "corely/pico/radio.h"

#include <stdbool.h>

#include "FreeRTOS.h"
#include "corely/status.h"
#include "pico/cyw43_arch.h"
#include "task.h"

static bool ready;

corely_status_t corely_pico_radio_start(void)
{
    if (ready || (xTaskGetSchedulerState() != taskSCHEDULER_RUNNING))
    {
        return CORELY_E_STATE;
    }
    if (cyw43_arch_init() != 0)
    {
        return CORELY_E_IO;
    }
    cyw43_arch_enable_sta_mode();
    ready = true;
    return CORELY_OK;
}

bool corely_pico_radio_ready(void)
{
    return ready;
}
