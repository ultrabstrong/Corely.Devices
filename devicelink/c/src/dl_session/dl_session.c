#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "corely/base64.h"
#include "corely/dl_session.h"
#include "corely/sign.h"
#include "corely/status.h"
#include "monocypher.h"

#define NONCE_BYTES 12U
#define NONCE_COUNTER_AT 4U
#define DIGEST_BYTES 32U

static const uint8_t prefix[] = {'s', 'e', 's', 's', 'i', 'o', 'n', '\n'};
static const uint8_t separator = 0x0AU;
static const uint8_t zeros[DL_SESSION_KEY_BYTES] = {0U};

#define MESSAGE_BYTES                                                                              \
    (sizeof(prefix) + DL_SESSION_CHALLENGE_LENGTH + 1U + DL_SESSION_SHARE_LENGTH + 1U +            \
     DL_SESSION_SHARE_LENGTH)

typedef struct
{
    uint8_t shared[DL_SESSION_KEY_BYTES];
    uint8_t transcript[DIGEST_BYTES];
} material_t;

void dl_session_end(dl_session_t *session)
{
    if (session != NULL)
    {
        crypto_wipe(session, sizeof(*session));
        session->active = false;
    }
}

static corely_status_t encode(char *out, size_t capacity, const uint8_t *data, size_t length)
{
    size_t written = 0U;
    corely_status_t status = corely_base64_encode(out, capacity - 1U, data, length, &written);

    if (status == CORELY_OK)
    {
        out[written] = '\0';
    }
    return status;
}

static corely_status_t agree(uint8_t shared[DL_SESSION_KEY_BYTES], const dl_session_hello_t *hello)
{
    uint8_t theirs[DL_SESSION_KEY_BYTES];
    size_t length = 0U;

    if (hello->share_length != DL_SESSION_SHARE_LENGTH)
    {
        return CORELY_E_INVALID;
    }
    corely_status_t status =
        corely_base64_decode(theirs, sizeof(theirs), hello->share, hello->share_length, &length);
    if ((status != CORELY_OK) || (length != sizeof(theirs)))
    {
        return CORELY_E_INVALID;
    }
    crypto_x25519(shared, hello->secret, theirs);
    return (crypto_verify32(shared, zeros) == 0) ? CORELY_E_REFUSED : CORELY_OK;
}

static corely_status_t transcribe(uint8_t transcript[DIGEST_BYTES], const dl_session_hello_t *hello,
                                  const dl_session_answer_t *answer)
{
    uint8_t message[MESSAGE_BYTES];
    size_t at = 0U;

    memcpy(message, prefix, sizeof(prefix));
    at += sizeof(prefix);
    memcpy(&message[at], hello->challenge, DL_SESSION_CHALLENGE_LENGTH);
    at += DL_SESSION_CHALLENGE_LENGTH;
    message[at] = separator;
    at++;
    memcpy(&message[at], hello->share, DL_SESSION_SHARE_LENGTH);
    at += DL_SESSION_SHARE_LENGTH;
    message[at] = separator;
    at++;
    memcpy(&message[at], answer->share, DL_SESSION_SHARE_LENGTH);
    return corely_sign_sha256(transcript, message, sizeof(message));
}

static corely_status_t introduce(material_t *material, const dl_session_hello_t *hello,
                                 dl_session_answer_t *answer)
{
    uint8_t share[DL_SESSION_KEY_BYTES];
    uint8_t signature[CORELY_SIGN_BYTES];

    crypto_x25519_public_key(share, hello->secret);
    corely_status_t status = encode(answer->share, sizeof(answer->share), share, sizeof(share));
    if (status == CORELY_OK)
    {
        status = transcribe(material->transcript, hello, answer);
    }
    if (status == CORELY_OK)
    {
        status = corely_sign_message(signature, hello->seed, material->transcript,
                                     sizeof(material->transcript));
    }
    if (status == CORELY_OK)
    {
        status = encode(answer->session, sizeof(answer->session), signature, sizeof(signature));
    }
    return status;
}

static void derive(dl_session_t *session, const material_t *material)
{
    uint8_t keys[2U * DL_SESSION_KEY_BYTES];

    crypto_blake2b(keys, sizeof(keys), (const uint8_t *)material, sizeof(*material));
    memcpy(session->receive_key, keys, DL_SESSION_KEY_BYTES);
    memcpy(session->send_key, &keys[DL_SESSION_KEY_BYTES], DL_SESSION_KEY_BYTES);
    crypto_wipe(keys, sizeof(keys));
    session->received = 0U;
    session->sent = 0U;
    session->active = true;
}

corely_status_t dl_session_start(dl_session_t *session, const dl_session_hello_t *hello,
                                 dl_session_answer_t *answer)
{
    material_t material;

    if ((session == NULL) || (hello == NULL) || (answer == NULL) || (hello->seed == NULL) ||
        (hello->secret == NULL) || (hello->challenge == NULL) || (hello->share == NULL))
    {
        return CORELY_E_INVALID;
    }
    dl_session_end(session);
    corely_status_t status = agree(material.shared, hello);
    if (status == CORELY_OK)
    {
        status = introduce(&material, hello, answer);
    }
    if (status == CORELY_OK)
    {
        derive(session, &material);
    }
    crypto_wipe(&material, sizeof(material));
    return status;
}

static uint64_t read_counter(const uint8_t bytes[DL_SESSION_COUNTER_BYTES])
{
    uint64_t counter = 0U;

    for (size_t i = 0U; i < DL_SESSION_COUNTER_BYTES; i++)
    {
        counter = (counter << 8U) | bytes[i];
    }
    return counter;
}

static void write_counter(uint8_t bytes[DL_SESSION_COUNTER_BYTES], uint64_t counter)
{
    for (size_t i = 0U; i < DL_SESSION_COUNTER_BYTES; i++)
    {
        bytes[i] = (uint8_t)(counter >> (8U * (DL_SESSION_COUNTER_BYTES - 1U - i)));
    }
}

static void start_cipher(crypto_aead_ctx *cipher, const uint8_t key[DL_SESSION_KEY_BYTES],
                         uint64_t counter)
{
    uint8_t nonce[NONCE_BYTES] = {0U};

    write_counter(&nonce[NONCE_COUNTER_AT], counter);
    crypto_aead_init_ietf(cipher, key, nonce);
}

static corely_status_t unseal(dl_session_t *session, uint8_t *line, size_t length,
                              dl_session_text_t *plaintext)
{
    size_t size = 0U;

    if (length > DL_SESSION_REQUEST_LINE_MAX)
    {
        return CORELY_E_TOO_LARGE;
    }
    if ((corely_base64_decode(line, length, (const char *)line, length, &size) != CORELY_OK) ||
        (size < DL_SESSION_OVERHEAD))
    {
        return CORELY_E_AUTH;
    }
    size_t text_size = size - DL_SESSION_OVERHEAD;
    if (text_size > DL_SESSION_REQUEST_MAX)
    {
        return CORELY_E_TOO_LARGE;
    }
    uint64_t counter = read_counter(line);
    if (counter <= session->received)
    {
        return CORELY_E_AUTH;
    }
    crypto_aead_ctx cipher;
    uint8_t *text = &line[DL_SESSION_COUNTER_BYTES];
    start_cipher(&cipher, session->receive_key, counter);
    int failed = crypto_aead_read(&cipher, text, &text[text_size], NULL, 0U, text, text_size);
    crypto_wipe(&cipher, sizeof(cipher));
    if (failed != 0)
    {
        return CORELY_E_AUTH;
    }
    session->received = counter;
    plaintext->data = text;
    plaintext->length = text_size;
    return CORELY_OK;
}

corely_status_t dl_session_open(dl_session_t *session, uint8_t *line, size_t length,
                                dl_session_text_t *plaintext)
{
    if ((session == NULL) || (line == NULL) || (plaintext == NULL))
    {
        return CORELY_E_INVALID;
    }
    if (!session->active)
    {
        return CORELY_E_STATE;
    }
    corely_status_t status = unseal(session, line, length, plaintext);
    if (status != CORELY_OK)
    {
        dl_session_end(session);
    }
    return status;
}

corely_status_t dl_session_seal(dl_session_t *session, const dl_session_text_t *plaintext,
                                char *line, size_t capacity, size_t *written)
{
    if ((session == NULL) || (plaintext == NULL) || (line == NULL) || (written == NULL) ||
        ((plaintext->data == NULL) && (plaintext->length > 0U)))
    {
        return CORELY_E_INVALID;
    }
    if ((!session->active) || (session->sent == UINT64_MAX))
    {
        return CORELY_E_STATE;
    }
    if ((plaintext->length > DL_SESSION_REPLY_MAX) ||
        ((DL_SESSION_LINE_LENGTH(plaintext->length) + 1U) > capacity))
    {
        return CORELY_E_TOO_LARGE;
    }
    crypto_aead_ctx cipher;
    size_t length = DL_SESSION_LINE_LENGTH(plaintext->length);
    size_t size = plaintext->length + DL_SESSION_OVERHEAD;
    uint8_t *raw = (uint8_t *)&line[length - size];
    uint8_t *text = &raw[DL_SESSION_COUNTER_BYTES];
    session->sent++;
    write_counter(raw, session->sent);
    start_cipher(&cipher, session->send_key, session->sent);
    crypto_aead_write(&cipher, text, &text[plaintext->length], NULL, 0U, plaintext->data,
                      plaintext->length);
    crypto_wipe(&cipher, sizeof(cipher));
    corely_status_t status = corely_base64_encode(line, length, raw, size, &length);
    if (status != CORELY_OK)
    {
        dl_session_end(session);
        return status;
    }
    line[length] = '\n';
    *written = length + 1U;
    return CORELY_OK;
}
