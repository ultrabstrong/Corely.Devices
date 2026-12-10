#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "corely/dl_frame.h"
#include "corely/dl_link.h"
#include "corely/dl_session.h"
#include "corely/dl_setup.h"
#include "corely/dl_text.h"
#include "corely/status.h"
#include "monocypher.h"

static uint32_t left_of(uint32_t limit, uint32_t passed)
{
    return (passed < limit) ? (limit - passed) : 0U;
}

static uint32_t least(uint32_t a, uint32_t b)
{
    return (a < b) ? a : b;
}

static void forget_request(dl_link_t *link)
{
    crypto_wipe(link->config.request, DL_LINK_REQUEST_MAX);
    dl_frame_reset(&link->frame);
    link->held = false;
}

static void forget_connection(dl_link_t *link)
{
    forget_request(link);
    link->sealed = false;
    link->sending = false;
    link->send_due = false;
    link->dropping = false;
    link->drop_due = false;
}

static void drop(dl_link_t *link, uint32_t now_ms)
{
    if (link->connected && (!link->dropping))
    {
        forget_connection(link);
        dl_setup_disconnected(link->config.setup);
        link->dropping = true;
        link->drop_due = true;
        link->dropping_at = now_ms;
    }
}

static void start_ending(dl_link_t *link, uint32_t now_ms)
{
    dl_setup_end(link->config.setup);
    link->phase = DL_LINK_ENDING;
    link->ending_at = now_ms;
}

static void close_run(dl_link_t *link)
{
    forget_connection(link);
    dl_setup_disconnected(link->config.setup);
    link->dropping = link->connected;
    link->phase = DL_LINK_CLOSED;
    link->ended_due = true;
}

static bool put_reply(dl_link_t *link)
{
    const dl_text_t *answer = &link->config.setup->answer;
    char *reply = link->config.reply;

    if (link->sealed)
    {
        dl_session_text_t plaintext = {(const uint8_t *)answer->data, answer->length};
        return dl_session_seal(&link->config.setup->session, &plaintext, reply, DL_LINK_REPLY_MAX,
                               &link->reply_length) == CORELY_OK;
    }
    memcpy(reply, answer->data, answer->length);
    reply[answer->length] = '\n';
    link->reply_length = answer->length + 1U;
    return true;
}

static bool take_step(dl_link_t *link, dl_setup_step_t step)
{
    if (step == DL_SETUP_WORKING)
    {
        link->working = true;
        link->work_due = true;
    }
    if ((step != DL_SETUP_ANSWERED) || link->dropping)
    {
        return true;
    }
    if (!put_reply(link))
    {
        return false;
    }
    link->sending = true;
    link->send_due = true;
    return true;
}

static void take_line(dl_link_t *link, uint32_t now_ms)
{
    dl_setup_t *setup = link->config.setup;
    dl_session_text_t text = {link->frame.line, link->frame.length};

    link->sealed = setup->session.active;
    if (link->sealed)
    {
        if (link->frame.too_long || (dl_session_open(&setup->session, link->frame.line,
                                                     link->frame.length, &text) != CORELY_OK))
        {
            drop(link, now_ms);
            return;
        }
    }
    else if (text.length > DL_FRAME_LINE_MAX)
    {
        text.length = 0U;
    }
    else
    {
    }
    dl_setup_step_t step = dl_setup_handle(setup, (const char *)text.data, text.length);
    forget_request(link);
    if (!take_step(link, step))
    {
        drop(link, now_ms);
    }
}

static bool is_busy(const dl_link_t *link)
{
    return link->sending || link->working;
}

static uint32_t idle_left(const dl_link_t *link, uint32_t now_ms)
{
    uint32_t limit = link->run.idle_ms;

    if (link->connected && (limit < DL_LINK_CONNECTED_IDLE_MS))
    {
        limit = DL_LINK_CONNECTED_IDLE_MS;
    }
    return least(left_of(limit, now_ms - link->heard_at),
                 left_of(DL_LINK_MAX_MS, now_ms - link->begun_at));
}

static uint32_t locked_left(const dl_link_t *link, uint32_t now_ms)
{
    if ((!link->connected) || link->dropping || (!link->config.setup->locked))
    {
        return DL_LINK_FOREVER;
    }
    return left_of(DL_LINK_LOCKED_MS, now_ms - link->connected_at);
}

static uint32_t ending_left(const dl_link_t *link, uint32_t now_ms)
{
    if (!link->connected)
    {
        return 0U;
    }
    if (link->dropping)
    {
        return left_of(DL_LINK_DROP_MS, now_ms - link->dropping_at);
    }
    return is_busy(link) ? left_of(DL_LINK_ENDING_MS, now_ms - link->ending_at) : 0U;
}

static void check_time(dl_link_t *link, uint32_t now_ms)
{
    if (link->phase == DL_LINK_OPEN)
    {
        if (link->config.setup->finished || (idle_left(link, now_ms) == 0U))
        {
            start_ending(link, now_ms);
        }
        else if (locked_left(link, now_ms) == 0U)
        {
            drop(link, now_ms);
        }
        else
        {
        }
    }
    if ((link->phase == DL_LINK_ENDING) && (ending_left(link, now_ms) == 0U))
    {
        if (link->connected && (!link->dropping))
        {
            drop(link, now_ms);
        }
        else
        {
            close_run(link);
        }
    }
}

static bool take_due(bool *due)
{
    bool was_due = *due;

    *due = false;
    return was_due;
}

corely_status_t dl_link_init(dl_link_t *link, const dl_link_config_t *config)
{
    if ((link == NULL) || (config == NULL) || (config->setup == NULL) ||
        (config->request == NULL) || (config->reply == NULL))
    {
        return CORELY_E_INVALID;
    }
    memset(link, 0, sizeof(*link));
    link->config = *config;
    corely_status_t status = dl_frame_init(&link->frame, config->request, DL_LINK_REQUEST_MAX);
    if (status != CORELY_OK)
    {
        return status;
    }
    return dl_frame_set_limit(&link->frame, DL_LINK_REQUEST_MAX);
}

void dl_link_begin(dl_link_t *link, const dl_link_run_t *run, uint32_t now_ms)
{
    forget_connection(link);
    dl_setup_disconnected(link->config.setup);
    dl_setup_begin(link->config.setup, run->locked);
    link->run = *run;
    link->phase = DL_LINK_OPEN;
    link->begun_at = now_ms;
    link->heard_at = now_ms;
    link->ended_due = false;
    drop(link, now_ms);
}

void dl_link_stop(dl_link_t *link, uint32_t now_ms)
{
    if (link->phase == DL_LINK_OPEN)
    {
        start_ending(link, now_ms);
    }
}

void dl_link_connected(dl_link_t *link, uint32_t now_ms)
{
    forget_connection(link);
    dl_setup_disconnected(link->config.setup);
    link->connected = true;
    link->connected_at = now_ms;
    if (link->phase != DL_LINK_OPEN)
    {
        drop(link, now_ms);
    }
}

void dl_link_disconnected(dl_link_t *link)
{
    forget_connection(link);
    link->connected = false;
    dl_setup_disconnected(link->config.setup);
}

size_t dl_link_feed(dl_link_t *link, uint32_t now_ms, const uint8_t *data, size_t length)
{
    size_t used = 0U;

    if ((!link->connected) || link->dropping)
    {
        return length;
    }
    if (link->held)
    {
        return 0U;
    }
    corely_status_t status = dl_frame_feed(&link->frame, data, length, &used);
    if (status == CORELY_E_INVALID)
    {
        return 0U;
    }
    if (link->frame.complete)
    {
        link->held = true;
        link->heard_at = now_ms;
    }
    return used;
}

void dl_link_sent(dl_link_t *link)
{
    link->sending = false;
}

void dl_link_worked(dl_link_t *link, uint32_t now_ms)
{
    if (link->working)
    {
        link->working = false;
        if (!take_step(link, dl_setup_finish(link->config.setup)))
        {
            drop(link, now_ms);
        }
    }
}

dl_link_step_t dl_link_next(dl_link_t *link, uint32_t now_ms)
{
    if (link->held && (!is_busy(link)))
    {
        take_line(link, now_ms);
    }
    check_time(link, now_ms);
    if (take_due(&link->send_due))
    {
        return DL_LINK_SEND;
    }
    if (take_due(&link->work_due))
    {
        return DL_LINK_WORK;
    }
    if (take_due(&link->drop_due))
    {
        return DL_LINK_DROP;
    }
    return take_due(&link->ended_due) ? DL_LINK_ENDED : DL_LINK_WAIT;
}

uint32_t dl_link_wait_ms(const dl_link_t *link, uint32_t now_ms)
{
    if (link->phase == DL_LINK_OPEN)
    {
        return least(idle_left(link, now_ms), locked_left(link, now_ms));
    }
    return (link->phase == DL_LINK_ENDING) ? ending_left(link, now_ms) : DL_LINK_FOREVER;
}
