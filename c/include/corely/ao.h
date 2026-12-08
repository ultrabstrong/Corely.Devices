#ifndef CORELY_AO_H
#define CORELY_AO_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "corely/port/os.h"
#include "corely/status.h"

#define CORELY_EVENT_DATA_MAX 32U

typedef struct
{
    uint16_t signal;
    uint16_t length;
    uint8_t data[CORELY_EVENT_DATA_MAX];
} corely_event_t;

typedef void (*corely_ao_dispatch_t)(void *state, const corely_event_t *event);

typedef struct
{
    const char *name;
    uint8_t priority;
    uint8_t *stack;
    size_t stack_bytes;
    corely_event_t *queue_storage;
    size_t queue_length;
    corely_ao_dispatch_t dispatch;
    void *state;
} corely_ao_config_t;

typedef struct
{
    corely_os_task_t task;
    corely_os_queue_t queue;
    corely_ao_dispatch_t dispatch;
    void *state;
    uint32_t dropped;
    bool started;
} corely_ao_t;

typedef struct
{
    corely_os_timer_t timer;
    corely_ao_t *target;
    uint32_t missed;
    uint16_t signal;
} corely_ao_timer_t;

CORELY_MUST_CHECK corely_status_t corely_ao_start(corely_ao_t *ao,
                                                  const corely_ao_config_t *config);

CORELY_MUST_CHECK corely_status_t corely_ao_post(corely_ao_t *ao, uint16_t signal, const void *data,
                                                 size_t length);

CORELY_MUST_CHECK corely_status_t corely_ao_timer_init(corely_ao_timer_t *timer,
                                                       corely_ao_t *target, uint16_t signal);

CORELY_MUST_CHECK corely_status_t corely_ao_timer_start(corely_ao_timer_t *timer, uint32_t delay_ms,
                                                        uint32_t period_ms);

CORELY_MUST_CHECK corely_status_t corely_ao_timer_stop(corely_ao_timer_t *timer);

#endif
