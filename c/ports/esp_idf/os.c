#include "corely/port/os.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "corely/status.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "freertos/timers.h"

#define US_PER_MS 1000

typedef struct
{
    StaticTask_t memory;
    TaskHandle_t handle;
    corely_os_entry_t entry;
    void *argument;
} esp_task_t;

typedef struct
{
    StaticQueue_t memory;
    QueueHandle_t handle;
} esp_queue_t;

typedef struct
{
    StaticTimer_t memory;
    TimerHandle_t handle;
    corely_os_timer_callback_t callback;
    void *argument;
    TickType_t delay;
    TickType_t period;
} esp_timer_t;

_Static_assert(sizeof(esp_task_t) <= sizeof(corely_os_task_t), "corely_os_task_t is too small");
_Static_assert(sizeof(esp_queue_t) <= sizeof(corely_os_queue_t), "corely_os_queue_t is too small");
_Static_assert(sizeof(esp_timer_t) <= sizeof(corely_os_timer_t), "corely_os_timer_t is too small");
_Static_assert(configTICK_RATE_HZ == 1000, "a tick is a millisecond");

static esp_task_t *esp_task(corely_os_task_t *task)
{
    return (esp_task_t *)(void *)task->storage;
}

static esp_queue_t *esp_queue(corely_os_queue_t *queue)
{
    return (esp_queue_t *)(void *)queue->storage;
}

static esp_timer_t *esp_timer(corely_os_timer_t *timer)
{
    return (esp_timer_t *)(void *)timer->storage;
}

static bool in_interrupt(void)
{
    return xPortInIsrContext() != 0;
}

static TickType_t ticks(uint32_t ms)
{
    const TickType_t most = portMAX_DELAY - 1U;

    if (ms == 0U)
    {
        return 1U;
    }
    return (ms > most) ? most : (TickType_t)ms;
}

uint32_t corely_now_ms(void)
{
    return (uint32_t)(esp_timer_get_time() / US_PER_MS);
}

void corely_os_delay_ms(uint32_t delay_ms)
{
    vTaskDelay(ticks((delay_ms < UINT32_MAX) ? (delay_ms + 1U) : delay_ms));
}

corely_status_t corely_os_queue_init(corely_os_queue_t *queue, uint8_t *storage, size_t item_bytes,
                                     size_t length)
{
    if ((queue == NULL) || (storage == NULL) || (item_bytes == 0U) || (length == 0U))
    {
        return CORELY_E_INVALID;
    }
    esp_queue_t *q = esp_queue(queue);
    q->handle =
        xQueueCreateStatic((UBaseType_t)length, (UBaseType_t)item_bytes, storage, &q->memory);
    return (q->handle != NULL) ? CORELY_OK : CORELY_E_INVALID;
}

corely_status_t corely_os_queue_send(corely_os_queue_t *queue, const void *item)
{
    BaseType_t woken = pdFALSE;
    BaseType_t sent = pdFALSE;

    if ((queue == NULL) || (item == NULL))
    {
        return CORELY_E_INVALID;
    }
    QueueHandle_t handle = esp_queue(queue)->handle;
    if (in_interrupt())
    {
        sent = xQueueSendToBackFromISR(handle, item, &woken);
        portYIELD_FROM_ISR(woken);
    }
    else
    {
        sent = xQueueSendToBack(handle, item, 0U);
    }
    return (sent == pdPASS) ? CORELY_OK : CORELY_E_FULL;
}

corely_status_t corely_os_queue_receive(corely_os_queue_t *queue, void *item)
{
    if ((queue == NULL) || (item == NULL))
    {
        return CORELY_E_INVALID;
    }
    return (xQueueReceive(esp_queue(queue)->handle, item, 0U) == pdPASS) ? CORELY_OK
                                                                         : CORELY_E_NOT_FOUND;
}

static void run_task(void *argument)
{
    const esp_task_t *task = (const esp_task_t *)argument;

    for (;;)
    {
        task->entry(task->argument);
        (void)ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    }
}

static bool is_startable(const corely_os_task_config_t *config)
{
    return (config->entry != NULL) && (config->stack != NULL) &&
           (config->stack_bytes >= (configMINIMAL_STACK_SIZE * sizeof(StackType_t))) &&
           (config->priority < configTIMER_TASK_PRIORITY);
}

corely_status_t corely_os_task_start(corely_os_task_t *task, const corely_os_task_config_t *config)
{
    if ((task == NULL) || (config == NULL) || !is_startable(config))
    {
        return CORELY_E_INVALID;
    }
    esp_task_t *t = esp_task(task);
    t->entry = config->entry;
    t->argument = config->argument;
    t->handle = xTaskCreateStatic(
        run_task, config->name, (configSTACK_DEPTH_TYPE)(config->stack_bytes / sizeof(StackType_t)),
        t, config->priority, (StackType_t *)(void *)config->stack, &t->memory);
    return (t->handle != NULL) ? CORELY_OK : CORELY_E_INVALID;
}

corely_status_t corely_os_task_wake(corely_os_task_t *task)
{
    BaseType_t woken = pdFALSE;

    if (task == NULL)
    {
        return CORELY_E_INVALID;
    }
    TaskHandle_t handle = esp_task(task)->handle;
    if (in_interrupt())
    {
        vTaskNotifyGiveFromISR(handle, &woken);
        portYIELD_FROM_ISR(woken);
    }
    else
    {
        (void)xTaskNotifyGive(handle);
    }
    return CORELY_OK;
}

static void fire(TimerHandle_t handle)
{
    esp_timer_t *timer = (esp_timer_t *)pvTimerGetTimerID(handle);

    if ((timer->period > 0U) && (timer->delay != timer->period) &&
        (xTimerChangePeriod(handle, timer->period, 0U) == pdPASS))
    {
        timer->delay = timer->period;
    }
    timer->callback(timer->argument);
}

corely_status_t corely_os_timer_init(corely_os_timer_t *timer, corely_os_timer_callback_t callback,
                                     void *argument)
{
    if ((timer == NULL) || (callback == NULL))
    {
        return CORELY_E_INVALID;
    }
    esp_timer_t *t = esp_timer(timer);
    t->callback = callback;
    t->argument = argument;
    t->delay = 1U;
    t->period = 0U;
    t->handle = xTimerCreateStatic("corely", 1U, pdFALSE, t, fire, &t->memory);
    return (t->handle != NULL) ? CORELY_OK : CORELY_E_INVALID;
}

corely_status_t corely_os_timer_start(corely_os_timer_t *timer, uint32_t delay_ms,
                                      uint32_t period_ms)
{
    if (timer == NULL)
    {
        return CORELY_E_INVALID;
    }
    esp_timer_t *t = esp_timer(timer);
    if (xTimerStop(t->handle, 0U) != pdPASS)
    {
        return CORELY_E_FULL;
    }
    t->delay = ticks(delay_ms);
    t->period = (period_ms > 0U) ? ticks(period_ms) : 0U;
    vTimerSetReloadMode(t->handle, (period_ms > 0U) ? pdTRUE : pdFALSE);
    return (xTimerChangePeriod(t->handle, t->delay, 0U) == pdPASS) ? CORELY_OK : CORELY_E_FULL;
}

corely_status_t corely_os_timer_stop(corely_os_timer_t *timer)
{
    if (timer == NULL)
    {
        return CORELY_E_INVALID;
    }
    return (xTimerStop(esp_timer(timer)->handle, 0U) == pdPASS) ? CORELY_OK : CORELY_E_FULL;
}
