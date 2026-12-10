#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "corely/base64.h"
#include "corely/dl_nearby.h"
#include "corely/dl_text.h"
#include "corely/fmt.h"
#include "corely/port/sha256.h"
#include "corely/sign.h"
#include "corely/status.h"

#define MESSAGE_MAX 96U

static const char *const errors[DL_NEARBY_RESULT_COUNT] = {
    [DL_NEARBY_OK] = "",
    [DL_NEARBY_NO_KEY] = "this device does not know its owner's key yet",
    [DL_NEARBY_NO_TIME] = "this device does not know the time yet",
    [DL_NEARBY_BAD_EXPIRES] = "expires must be a whole number of seconds",
    [DL_NEARBY_OTHER_DEVICE] = "the pass is for another device",
    [DL_NEARBY_OTHER_CONNECTION] = "the pass is for another connection",
    [DL_NEARBY_EXPIRED] = "the pass has expired",
    [DL_NEARBY_TOO_LONG] = "the pass lasts longer than 600 seconds",
    [DL_NEARBY_NOT_SIGNED] = "the pass is not signed by the owner",
};

static bool is_length(dl_text_t text, size_t length)
{
    return (text.data != NULL) && (text.length == length);
}

static bool read_mac(char out[DL_NEARBY_MAC_LENGTH], dl_text_t mac)
{
    if (!is_length(mac, DL_NEARBY_MAC_LENGTH))
    {
        return false;
    }
    for (size_t i = 0U; i < DL_NEARBY_MAC_LENGTH; i++)
    {
        out[i] = dl_text_lower(mac.data[i]);
    }
    return true;
}

static bool is_for_this_device(const dl_nearby_pass_t *given, const dl_nearby_known_t *known)
{
    char named[DL_NEARBY_MAC_LENGTH];
    char own[DL_NEARBY_MAC_LENGTH];

    return read_mac(named, given->mac) && read_mac(own, known->mac) &&
           (memcmp(named, own, sizeof(own)) == 0);
}

static bool is_for_this_connection(const dl_nearby_pass_t *given, const dl_nearby_known_t *known)
{
    return is_length(known->challenge, DL_NEARBY_CHALLENGE_LENGTH) &&
           is_length(given->challenge, DL_NEARBY_CHALLENGE_LENGTH) &&
           (memcmp(given->challenge.data, known->challenge.data, DL_NEARBY_CHALLENGE_LENGTH) == 0);
}

static bool decode(uint8_t *out, size_t length, dl_text_t text)
{
    size_t written = 0U;

    return (text.data != NULL) &&
           (corely_base64_decode(out, length, text.data, text.length, &written) == CORELY_OK) &&
           (written == length);
}

static bool is_signed(const dl_nearby_pass_t *given, const dl_nearby_known_t *known)
{
    uint8_t signature[CORELY_SIGN_BYTES];
    uint8_t key[CORELY_SIGN_PUBLIC_BYTES];
    uint8_t digest[CORELY_SHA256_BYTES];
    char mac[DL_NEARBY_MAC_LENGTH];
    char message[MESSAGE_MAX];
    size_t length = 0U;

    if ((!decode(signature, sizeof(signature), given->signature)) ||
        (!decode(key, sizeof(key), known->key)) || (!read_mac(mac, known->mac)))
    {
        return false;
    }
    corely_status_t status = corely_fmt(
        message, sizeof(message), &length, "nearby\n%.*s\n%.*s\n%lu", (int)sizeof(mac), mac,
        (int)known->challenge.length, known->challenge.data, (unsigned long)given->expires);
    if (status == CORELY_OK)
    {
        status = corely_sign_sha256(digest, (const uint8_t *)message, length);
    }
    if (status == CORELY_OK)
    {
        status = corely_sign_verify(signature, key, digest, sizeof(digest));
    }
    return status == CORELY_OK;
}

dl_nearby_result_t dl_nearby_check(const dl_nearby_pass_t *given, const dl_nearby_known_t *known)
{
    if ((known == NULL) || (known->key.data == NULL) || (known->key.length == 0U))
    {
        return DL_NEARBY_NO_KEY;
    }
    if ((!known->has_now) || (known->now < 0) ||
        (known->now > ((int64_t)UINT32_MAX - DL_NEARBY_LONGEST_S)))
    {
        return DL_NEARBY_NO_TIME;
    }
    if ((given == NULL) || (!given->has_expires))
    {
        return DL_NEARBY_BAD_EXPIRES;
    }
    if (!is_for_this_device(given, known))
    {
        return DL_NEARBY_OTHER_DEVICE;
    }
    if (!is_for_this_connection(given, known))
    {
        return DL_NEARBY_OTHER_CONNECTION;
    }
    if (known->now > given->expires)
    {
        return DL_NEARBY_EXPIRED;
    }
    if ((given->expires - known->now) > DL_NEARBY_LONGEST_S)
    {
        return DL_NEARBY_TOO_LONG;
    }
    return is_signed(given, known) ? DL_NEARBY_OK : DL_NEARBY_NOT_SIGNED;
}

const char *dl_nearby_error(dl_nearby_result_t result)
{
    return (result < DL_NEARBY_RESULT_COUNT) ? errors[result] : errors[DL_NEARBY_NOT_SIGNED];
}
