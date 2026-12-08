#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "corely/ao.h"
#include "corely/port/os.h"
#include "corely/status.h"

static void run(void *argument)
{
    corely_ao_t *ao = (corely_ao_t *)argument;
    corely_event_t event;

    while (corely_os_queue_receive(&ao->queue, &event) == CORELY_OK)
    {
        ao->dispatch(ao->state, &event);
    }
}

corely_status_t corely_ao_start(corely_ao_t *ao, const corely_ao_config_t *config)
{
    if ((ao == NULL) || (config == NULL) || (config->dispatch == NULL) ||
        (config->queue_storage == NULL) || (config->queue_length == 0U))
    {
        return CORELY_E_INVALID;
    }
    if (ao->started)
    {
        return CORELY_E_STATE;
    }
    ao->dispatch = config->dispatch;
    ao->state = config->state;
    ao->dropped = 0U;
    corely_status_t status = corely_os_queue_init(&ao->queue, (uint8_t *)config->queue_storage,
                                                  sizeof(corely_event_t), config->queue_length);
    if (status != CORELY_OK)
    {
        return status;
    }
    corely_os_task_config_t task = {
        config->name, config->priority, config->stack, config->stack_bytes, run, ao};
    status = corely_os_task_start(&ao->task, &task);
    ao->started = status == CORELY_OK;
    return status;
}

corely_status_t corely_ao_post(corely_ao_t *ao, uint16_t signal, const void *data, size_t length)
{
    corely_event_t event;

    if ((ao == NULL) || ((data == NULL) && (length > 0U)))
    {
        return CORELY_E_INVALID;
    }
    if (length > CORELY_EVENT_DATA_MAX)
    {
        return CORELY_E_TOO_LARGE;
    }
    if (!ao->started)
    {
        return CORELY_E_STATE;
    }
    event.signal = signal;
    event.length = (uint16_t)length;
    memset(event.data, 0, sizeof(event.data));
    if (length > 0U)
    {
        memcpy(event.data, data, length);
    }
    corely_status_t status = corely_os_queue_send(&ao->queue, &event);
    if (status != CORELY_OK)
    {
        ao->dropped++;
        return status;
    }
    return corely_os_task_wake(&ao->task);
}

static void timer_fired(void *argument)
{
    corely_ao_timer_t *timer = (corely_ao_timer_t *)argument;

    if (corely_ao_post(timer->target, timer->signal, NULL, 0U) != CORELY_OK)
    {
        timer->missed++;
    }
}

corely_status_t corely_ao_timer_init(corely_ao_timer_t *timer, corely_ao_t *target, uint16_t signal)
{
    if ((timer == NULL) || (target == NULL))
    {
        return CORELY_E_INVALID;
    }
    timer->target = target;
    timer->missed = 0U;
    timer->signal = signal;
    return corely_os_timer_init(&timer->timer, timer_fired, timer);
}

corely_status_t corely_ao_timer_start(corely_ao_timer_t *timer, uint32_t delay_ms,
                                      uint32_t period_ms)
{
    if (timer == NULL)
    {
        return CORELY_E_INVALID;
    }
    return corely_os_timer_start(&timer->timer, delay_ms, period_ms);
}

corely_status_t corely_ao_timer_stop(corely_ao_timer_t *timer)
{
    if (timer == NULL)
    {
        return CORELY_E_INVALID;
    }
    return corely_os_timer_stop(&timer->timer);
}
