#ifndef CORELY_PORT_OS_H
#define CORELY_PORT_OS_H

#include <stddef.h>
#include <stdint.h>

#include "corely/status.h"

#define CORELY_OS_TASK_WORDS 48U
#define CORELY_OS_QUEUE_WORDS 24U
#define CORELY_OS_TIMER_WORDS 16U

typedef void (*corely_os_entry_t)(void *argument);

typedef void (*corely_os_timer_callback_t)(void *argument);

typedef struct
{
    uint64_t storage[CORELY_OS_TASK_WORDS];
} corely_os_task_t;

typedef struct
{
    uint64_t storage[CORELY_OS_QUEUE_WORDS];
} corely_os_queue_t;

typedef struct
{
    uint64_t storage[CORELY_OS_TIMER_WORDS];
} corely_os_timer_t;

typedef struct
{
    const char *name;
    uint8_t priority;
    uint8_t *stack;
    size_t stack_bytes;
    corely_os_entry_t entry;
    void *argument;
} corely_os_task_config_t;

CORELY_MUST_CHECK corely_status_t corely_os_queue_init(corely_os_queue_t *queue, uint8_t *storage,
                                                       size_t item_bytes, size_t length);

CORELY_MUST_CHECK corely_status_t corely_os_queue_send(corely_os_queue_t *queue, const void *item);

CORELY_MUST_CHECK corely_status_t corely_os_queue_receive(corely_os_queue_t *queue, void *item);

CORELY_MUST_CHECK corely_status_t corely_os_task_start(corely_os_task_t *task,
                                                       const corely_os_task_config_t *config);

CORELY_MUST_CHECK corely_status_t corely_os_task_wake(corely_os_task_t *task);

CORELY_MUST_CHECK corely_status_t corely_os_timer_init(corely_os_timer_t *timer,
                                                       corely_os_timer_callback_t callback,
                                                       void *argument);

CORELY_MUST_CHECK corely_status_t corely_os_timer_start(corely_os_timer_t *timer, uint32_t delay_ms,
                                                        uint32_t period_ms);

CORELY_MUST_CHECK corely_status_t corely_os_timer_stop(corely_os_timer_t *timer);

void corely_os_delay_ms(uint32_t delay_ms);

uint32_t corely_now_ms(void);

#endif
