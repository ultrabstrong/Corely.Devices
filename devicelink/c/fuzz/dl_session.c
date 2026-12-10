#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "corely/dl_session.h"
#include "corely/status.h"

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size);

static uint8_t incoming[DL_SESSION_REPLY_LINE_MAX];
static char outgoing[DL_SESSION_REPLY_LINE_MAX];
static dl_session_t session;

static void renew(void)
{
    memset(&session, 0, sizeof(session));
    memset(session.receive_key, 1, sizeof(session.receive_key));
    memset(session.send_key, 1, sizeof(session.send_key));
    session.active = true;
}

static void open_anything(const uint8_t *data, size_t size)
{
    dl_session_text_t text;
    size_t length = (size < sizeof(incoming)) ? size : sizeof(incoming);

    renew();
    memcpy(incoming, data, length);
    if ((dl_session_open(&session, incoming, length, &text) == CORELY_OK) != session.active)
    {
        __builtin_trap();
    }
}

static void round_trip(const uint8_t *data, size_t size)
{
    dl_session_text_t given = {data, size};
    dl_session_text_t text;
    size_t written = 0U;

    renew();
    if ((size > DL_SESSION_REQUEST_MAX) ||
        (dl_session_seal(&session, &given, outgoing, sizeof(outgoing), &written) != CORELY_OK))
    {
        return;
    }
    memcpy(incoming, outgoing, written - 1U);
    if ((dl_session_open(&session, incoming, written - 1U, &text) != CORELY_OK) ||
        (text.length != size) || ((size > 0U) && (memcmp(text.data, data, size) != 0)))
    {
        __builtin_trap();
    }
}

static void start_with(const uint8_t *data, size_t size)
{
    static const uint8_t secret[DL_SESSION_KEY_BYTES] = {7U};
    static const char challenge[] = "00112233445566778899aabbccddeeff";
    dl_session_hello_t hello = {secret, secret, challenge, (const char *)data, size};
    dl_session_answer_t answer;

    if ((dl_session_start(&session, &hello, &answer) == CORELY_OK) != session.active)
    {
        __builtin_trap();
    }
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
    open_anything(data, size);
    round_trip(data, size);
    if (size == DL_SESSION_SHARE_LENGTH)
    {
        start_with(data, size);
    }
    return 0;
}
