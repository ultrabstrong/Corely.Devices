#ifndef CORELY_DL_LINK_H
#define CORELY_DL_LINK_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "corely/dl_frame.h"
#include "corely/dl_session.h"
#include "corely/dl_setup.h"
#include "corely/status.h"

#define DL_LINK_IDLE_MS 60000U
#define DL_LINK_CONNECTED_IDLE_MS 180000U
#define DL_LINK_MAX_MS 600000U
#define DL_LINK_LOCKED_MS 30000U
#define DL_LINK_ENDING_MS 300U
#define DL_LINK_DROP_MS 200U
#define DL_LINK_FOREVER UINT32_MAX

#define DL_LINK_REQUEST_MAX DL_SESSION_REQUEST_LINE_MAX
#define DL_LINK_REPLY_MAX DL_SESSION_REPLY_LINE_MAX

typedef enum
{
    DL_LINK_WAIT,
    DL_LINK_SEND,
    DL_LINK_WORK,
    DL_LINK_DROP,
    DL_LINK_ENDED
} dl_link_step_t;

typedef enum
{
    DL_LINK_CLOSED,
    DL_LINK_OPEN,
    DL_LINK_ENDING
} dl_link_phase_t;

typedef struct
{
    dl_setup_t *setup;
    uint8_t *request;
    char *reply;
} dl_link_config_t;

typedef struct
{
    bool locked;
    uint32_t idle_ms;
} dl_link_run_t;

typedef struct
{
    dl_link_config_t config;
    dl_frame_t frame;
    dl_link_phase_t phase;
    dl_link_run_t run;
    uint32_t begun_at;
    uint32_t heard_at;
    uint32_t connected_at;
    uint32_t ending_at;
    uint32_t dropping_at;
    size_t reply_length;
    bool connected;
    bool dropping;
    bool held;
    bool sealed;
    bool sending;
    bool working;
    bool send_due;
    bool work_due;
    bool drop_due;
    bool ended_due;
} dl_link_t;

CORELY_MUST_CHECK corely_status_t dl_link_init(dl_link_t *link, const dl_link_config_t *config);

void dl_link_begin(dl_link_t *link, const dl_link_run_t *run, uint32_t now_ms);

void dl_link_stop(dl_link_t *link, uint32_t now_ms);

void dl_link_connected(dl_link_t *link, uint32_t now_ms);

void dl_link_disconnected(dl_link_t *link);

size_t dl_link_feed(dl_link_t *link, uint32_t now_ms, const uint8_t *data, size_t length);

void dl_link_sent(dl_link_t *link);

void dl_link_worked(dl_link_t *link, uint32_t now_ms);

dl_link_step_t dl_link_next(dl_link_t *link, uint32_t now_ms);

uint32_t dl_link_wait_ms(const dl_link_t *link, uint32_t now_ms);

#endif
