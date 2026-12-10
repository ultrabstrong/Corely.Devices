#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "corely/host/os.h"
#include "corely/port/os.h"
#include "corely/status.h"

typedef struct
{
    uint8_t *storage;
    size_t item_bytes;
    size_t length;
    size_t head;
    size_t count;
} host_queue_t;

typedef struct
{
    corely_os_entry_t entry;
    void *argument;
    uint8_t priority;
    bool runnable;
} host_task_t;

typedef struct
{
    corely_os_timer_callback_t callback;
    void *argument;
    bool active;
    uint32_t due;
    uint32_t period;
    uint32_t order;
} host_timer_t;

_Static_assert(sizeof(host_queue_t) <= sizeof(corely_os_queue_t), "corely_os_queue_t is too small");
_Static_assert(sizeof(host_task_t) <= sizeof(corely_os_task_t), "corely_os_task_t is too small");
_Static_assert(sizeof(host_timer_t) <= sizeof(corely_os_timer_t), "corely_os_timer_t is too small");

static host_task_t *tasks[CORELY_HOST_TASKS];
static size_t task_count;
static host_timer_t *timers[CORELY_HOST_TIMERS];
static size_t timer_count;
static uint32_t now;
static uint32_t started;
static host_task_t *current;
static uint32_t dispatched;
static bool exhausted;

static host_queue_t *host_queue(corely_os_queue_t *queue)
{
    return (host_queue_t *)(void *)queue->storage;
}

static host_task_t *host_task(corely_os_task_t *task)
{
    return (host_task_t *)(void *)task->storage;
}

static host_timer_t *host_timer(corely_os_timer_t *timer)
{
    return (host_timer_t *)(void *)timer->storage;
}

void corely_host_os_reset(uint32_t now_ms)
{
    memset(tasks, 0, sizeof(tasks));
    memset(timers, 0, sizeof(timers));
    task_count = 0U;
    timer_count = 0U;
    now = now_ms;
    started = 0U;
    current = NULL;
    dispatched = 0U;
    exhausted = false;
}

uint32_t corely_now_ms(void)
{
    return now;
}

corely_status_t corely_os_queue_init(corely_os_queue_t *queue, uint8_t *storage, size_t item_bytes,
                                     size_t length)
{
    if ((queue == NULL) || (storage == NULL) || (item_bytes == 0U) || (length == 0U))
    {
        return CORELY_E_INVALID;
    }
    host_queue_t *q = host_queue(queue);
    q->storage = storage;
    q->item_bytes = item_bytes;
    q->length = length;
    q->head = 0U;
    q->count = 0U;
    return CORELY_OK;
}

corely_status_t corely_os_queue_send(corely_os_queue_t *queue, const void *item)
{
    if ((queue == NULL) || (item == NULL))
    {
        return CORELY_E_INVALID;
    }
    host_queue_t *q = host_queue(queue);
    if (q->count == q->length)
    {
        return CORELY_E_FULL;
    }
    size_t slot = (q->head + q->count) % q->length;
    memcpy(&q->storage[slot * q->item_bytes], item, q->item_bytes);
    q->count++;
    return CORELY_OK;
}

static bool outranked(const host_task_t *task)
{
    for (size_t i = 0U; i < task_count; i++)
    {
        if (tasks[i]->runnable && (tasks[i]->priority > task->priority))
        {
            return true;
        }
    }
    return false;
}

corely_status_t corely_os_queue_receive(corely_os_queue_t *queue, void *item)
{
    if ((queue == NULL) || (item == NULL))
    {
        return CORELY_E_INVALID;
    }
    host_queue_t *q = host_queue(queue);
    if (q->count == 0U)
    {
        return CORELY_E_NOT_FOUND;
    }
    if (current != NULL)
    {
        if (outranked(current))
        {
            current->runnable = true;
            return CORELY_E_NOT_FOUND;
        }
        if (dispatched == CORELY_HOST_STEPS)
        {
            exhausted = true;
            return CORELY_E_STATE;
        }
        dispatched++;
    }
    memcpy(item, &q->storage[q->head * q->item_bytes], q->item_bytes);
    q->head = (q->head + 1U) % q->length;
    q->count--;
    return CORELY_OK;
}

corely_status_t corely_os_task_start(corely_os_task_t *task, const corely_os_task_config_t *config)
{
    if ((task == NULL) || (config == NULL) || (config->entry == NULL))
    {
        return CORELY_E_INVALID;
    }
    if (task_count == CORELY_HOST_TASKS)
    {
        return CORELY_E_FULL;
    }
    host_task_t *t = host_task(task);
    t->entry = config->entry;
    t->argument = config->argument;
    t->priority = config->priority;
    t->runnable = true;
    tasks[task_count] = t;
    task_count++;
    return CORELY_OK;
}

corely_status_t corely_os_task_wake(corely_os_task_t *task)
{
    if (task == NULL)
    {
        return CORELY_E_INVALID;
    }
    host_task(task)->runnable = true;
    return CORELY_OK;
}

static host_task_t *next_runnable(void)
{
    host_task_t *best = NULL;

    for (size_t i = 0U; i < task_count; i++)
    {
        if (tasks[i]->runnable && ((best == NULL) || (tasks[i]->priority > best->priority)))
        {
            best = tasks[i];
        }
    }
    return best;
}

corely_status_t corely_host_os_run(void)
{
    dispatched = 0U;
    exhausted = false;
    for (uint32_t step = 0U; step < CORELY_HOST_STEPS; step++)
    {
        host_task_t *task = next_runnable();
        if (task == NULL)
        {
            return CORELY_OK;
        }
        task->runnable = false;
        current = task;
        task->entry(task->argument);
        current = NULL;
        if (exhausted)
        {
            return CORELY_E_STATE;
        }
    }
    return CORELY_E_STATE;
}

corely_status_t corely_os_timer_init(corely_os_timer_t *timer, corely_os_timer_callback_t callback,
                                     void *argument)
{
    if ((timer == NULL) || (callback == NULL))
    {
        return CORELY_E_INVALID;
    }
    host_timer_t *t = host_timer(timer);
    bool known = false;

    for (size_t i = 0U; i < timer_count; i++)
    {
        known = known || (timers[i] == t);
    }
    if (!known && (timer_count == CORELY_HOST_TIMERS))
    {
        return CORELY_E_FULL;
    }
    t->callback = callback;
    t->argument = argument;
    t->active = false;
    if (!known)
    {
        timers[timer_count] = t;
        timer_count++;
    }
    return CORELY_OK;
}

corely_status_t corely_os_timer_start(corely_os_timer_t *timer, uint32_t delay_ms,
                                      uint32_t period_ms)
{
    if (timer == NULL)
    {
        return CORELY_E_INVALID;
    }
    host_timer_t *t = host_timer(timer);
    t->due = now + delay_ms;
    t->period = period_ms;
    t->active = true;
    t->order = started;
    started++;
    return CORELY_OK;
}

corely_status_t corely_os_timer_stop(corely_os_timer_t *timer)
{
    if (timer == NULL)
    {
        return CORELY_E_INVALID;
    }
    host_timer(timer)->active = false;
    return CORELY_OK;
}

static bool sooner(const host_timer_t *a, const host_timer_t *b)
{
    uint32_t a_left = a->due - now;
    uint32_t b_left = b->due - now;

    return (a_left < b_left) || ((a_left == b_left) && (a->order < b->order));
}

static host_timer_t *next_due(uint32_t within_ms)
{
    host_timer_t *best = NULL;

    for (size_t i = 0U; i < timer_count; i++)
    {
        host_timer_t *t = timers[i];
        if (t->active && ((t->due - now) <= within_ms) && ((best == NULL) || sooner(t, best)))
        {
            best = t;
        }
    }
    return best;
}

static bool is_past(uint32_t end)
{
    return (now - end) < (UINT32_MAX / 2U);
}

static bool fire_next(uint32_t end)
{
    host_timer_t *timer = next_due(is_past(end) ? 0U : (end - now));

    if (timer == NULL)
    {
        return false;
    }
    now = timer->due;
    if (timer->period > 0U)
    {
        timer->due = now + timer->period;
        timer->order = started;
        started++;
    }
    else
    {
        timer->active = false;
    }
    timer->callback(timer->argument);
    return true;
}

void corely_os_delay_ms(uint32_t delay_ms)
{
    uint32_t end = now + delay_ms;

    while (fire_next(end))
    {
    }
    now = is_past(end) ? now : end;
}

corely_status_t corely_host_os_advance(uint32_t elapsed_ms)
{
    uint32_t end = now + elapsed_ms;

    while (fire_next(end))
    {
        corely_status_t status = corely_host_os_run();
        if (status != CORELY_OK)
        {
            return status;
        }
    }
    now = is_past(end) ? now : end;
    return corely_host_os_run();
}
