#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "corely/json.h"
#include "corely/port/sha256.h"
#include "corely/sign.h"
#include "corely/status.h"
#include "corely/update.h"

#define TOKENS 24U
#define HEX_DIGEST 64U
#define HEX_SIGNATURE 128U
#define DIGITS_MAX 9U
#define DECIMAL_MAX 10U
#define C1_LEAD 0xC2U
#define C1_FIRST 0x80U
#define C1_LAST 0x9FU
#define SPACE 0x20U
#define DELETE 0x7FU
#define DAY_S 86400
#define SECOND_WAIT_DAYS 3

typedef struct
{
    corely_json_doc_t doc;
    corely_json_token_t tokens[TOKENS];
    char hex[HEX_SIGNATURE];
} manifest_t;

static const char hex_digits[] = "0123456789abcdef";

static size_t text_length(const char *text, size_t capacity)
{
    const char *end = (const char *)memchr(text, '\0', capacity);

    return (end == NULL) ? capacity : (size_t)(end - text);
}

static bool plain(const char *text, size_t length)
{
    if (length == 0U)
    {
        return false;
    }
    for (size_t i = 0U; i < length; i++)
    {
        uint8_t byte = (uint8_t)text[i];
        if ((byte <= SPACE) || (byte == DELETE))
        {
            return false;
        }
        if ((byte == C1_LEAD) && ((i + 1U) < length) && ((uint8_t)text[i + 1U] >= C1_FIRST) &&
            ((uint8_t)text[i + 1U] <= C1_LAST))
        {
            return false;
        }
    }
    return true;
}

static bool safe_path(const char *path, size_t length)
{
    size_t start = 0U;

    if (!plain(path, length) || (path[0] == '/'))
    {
        return false;
    }
    for (size_t i = 0U; i <= length; i++)
    {
        if ((i == length) || (path[i] == '/'))
        {
            if (((i - start) == 2U) && (path[start] == '.') && (path[start + 1U] == '.'))
            {
                return false;
            }
            start = i + 1U;
        }
    }
    return true;
}

static int hex_value(char digit, bool lower_only)
{
    if ((digit >= '0') && (digit <= '9'))
    {
        return digit - '0';
    }
    if ((digit >= 'a') && (digit <= 'f'))
    {
        return digit - 'a' + 10;
    }
    if (!lower_only && (digit >= 'A') && (digit <= 'F'))
    {
        return digit - 'A' + 10;
    }
    return -1;
}

static bool unhex(const char *hex, size_t length, uint8_t *out, bool lower_only)
{
    for (size_t i = 0U; i < length; i += 2U)
    {
        int high = hex_value(hex[i], lower_only);
        int low = hex_value(hex[i + 1U], lower_only);
        if ((high < 0) || (low < 0))
        {
            return false;
        }
        out[i / 2U] = (uint8_t)((high << 4) | low);
    }
    return true;
}

static corely_status_t member_string(const manifest_t *manifest, size_t object, const char *name,
                                     char *out, size_t capacity, size_t *length)
{
    size_t value = 0U;
    corely_status_t status = corely_json_find(&manifest->doc, object, name,
                                              text_length(name, CORELY_UPDATE_PATH_MAX), &value);

    if (status == CORELY_OK)
    {
        status = corely_json_get_string(&manifest->doc, value, out, capacity, length);
    }
    return (status == CORELY_E_NOT_FOUND) ? CORELY_E_INVALID : status;
}

static corely_status_t read_version(const manifest_t *manifest, corely_release_t *release)
{
    size_t length = 0U;
    corely_status_t status = member_string(manifest, 0U, "version", release->version,
                                           CORELY_UPDATE_VERSION_MAX, &length);

    if (status != CORELY_OK)
    {
        return status;
    }
    release->version[length] = '\0';
    return plain(release->version, length) ? CORELY_OK : CORELY_E_INVALID;
}

static corely_status_t read_size(const manifest_t *manifest, size_t file, corely_release_t *release)
{
    size_t value = 0U;
    int64_t size = 0;
    corely_status_t status = corely_json_find(&manifest->doc, file, "size", 4U, &value);

    if (status == CORELY_OK)
    {
        status = corely_json_get_int64(&manifest->doc, value, &size);
    }
    if ((status != CORELY_OK) || (size <= 0) || (size > (int64_t)UINT32_MAX))
    {
        return CORELY_E_INVALID;
    }
    release->size = (uint32_t)size;
    return CORELY_OK;
}

static corely_status_t read_file(manifest_t *manifest, corely_release_t *release)
{
    size_t files = 0U;
    size_t file = 0U;
    size_t length = 0U;
    corely_status_t status = corely_json_find(&manifest->doc, 0U, "files", 5U, &files);

    if ((status != CORELY_OK) || (corely_json_type(&manifest->doc, files) != CORELY_JSON_ARRAY) ||
        (corely_json_size(&manifest->doc, files) != 1U) ||
        (corely_json_item(&manifest->doc, files, 0U, &file) != CORELY_OK) ||
        (corely_json_type(&manifest->doc, file) != CORELY_JSON_OBJECT))
    {
        return CORELY_E_INVALID;
    }
    status = member_string(manifest, file, "path", release->path, CORELY_UPDATE_PATH_MAX, &length);
    if (status != CORELY_OK)
    {
        return status;
    }
    release->path[length] = '\0';
    if (!safe_path(release->path, length))
    {
        return CORELY_E_INVALID;
    }
    status = read_size(manifest, file, release);
    if (status == CORELY_OK)
    {
        status = member_string(manifest, file, "sha256", manifest->hex, HEX_DIGEST, &length);
    }
    if ((status == CORELY_OK) &&
        ((length != HEX_DIGEST) || !unhex(manifest->hex, HEX_DIGEST, release->sha256, true)))
    {
        status = CORELY_E_INVALID;
    }
    return status;
}

static size_t decimal(uint32_t value, char out[DECIMAL_MAX])
{
    char reversed[DECIMAL_MAX];
    size_t count = 0U;

    do
    {
        reversed[count] = (char)('0' + (value % 10U));
        value /= 10U;
        count++;
    } while (value > 0U);
    for (size_t i = 0U; i < count; i++)
    {
        out[i] = reversed[count - 1U - i];
    }
    return count;
}

static corely_status_t signed_digest(const corely_release_t *release,
                                     uint8_t digest[CORELY_SHA256_BYTES])
{
    corely_sha256_t hash;
    char number[DECIMAL_MAX];
    char hex[HEX_DIGEST];
    size_t digits = decimal(release->size, number);

    for (size_t i = 0U; i < CORELY_SHA256_BYTES; i++)
    {
        hex[2U * i] = hex_digits[release->sha256[i] >> 4U];
        hex[(2U * i) + 1U] = hex_digits[release->sha256[i] & 0x0FU];
    }
    corely_status_t status = corely_sha256_start(&hash);

    const struct
    {
        const void *data;
        size_t length;
    } parts[] = {{release->version, text_length(release->version, sizeof(release->version))},
                 {"\n", 1U},
                 {release->path, text_length(release->path, sizeof(release->path))},
                 {" ", 1U},
                 {number, digits},
                 {" ", 1U},
                 {hex, sizeof(hex)}};

    for (size_t i = 0U; (i < (sizeof(parts) / sizeof(parts[0]))) && (status == CORELY_OK); i++)
    {
        status = corely_sha256_update(&hash, (const uint8_t *)parts[i].data, parts[i].length);
    }
    if (status == CORELY_OK)
    {
        status = corely_sha256_finish(&hash, digest);
    }
    return status;
}

static corely_status_t check_signature(manifest_t *manifest, const corely_release_t *release,
                                       const uint8_t public_key[CORELY_SIGN_PUBLIC_BYTES])
{
    uint8_t signature[CORELY_SIGN_BYTES];
    uint8_t digest[CORELY_SHA256_BYTES];
    size_t length = 0U;
    corely_status_t status =
        member_string(manifest, 0U, "signature", manifest->hex, HEX_SIGNATURE, &length);

    if ((status == CORELY_E_INVALID) || (status == CORELY_E_TOO_LARGE) ||
        ((status == CORELY_OK) &&
         ((length != HEX_SIGNATURE) || !unhex(manifest->hex, HEX_SIGNATURE, signature, false))))
    {
        return CORELY_E_AUTH;
    }
    if (status == CORELY_OK)
    {
        status = signed_digest(release, digest);
    }
    if (status == CORELY_OK)
    {
        status = corely_sign_verify(signature, public_key, digest, sizeof(digest));
    }
    return status;
}

corely_status_t corely_release_parse(corely_release_t *release, const char *text, size_t length,
                                     const uint8_t public_key[CORELY_SIGN_PUBLIC_BYTES])
{
    manifest_t manifest;

    if ((release == NULL) || (text == NULL) || (public_key == NULL))
    {
        return CORELY_E_INVALID;
    }
    memset(release, 0, sizeof(*release));
    corely_status_t status =
        corely_json_parse(&manifest.doc, text, length, manifest.tokens, TOKENS);
    if ((status == CORELY_OK) && (corely_json_type(&manifest.doc, 0U) != CORELY_JSON_OBJECT))
    {
        status = CORELY_E_INVALID;
    }
    if (status == CORELY_OK)
    {
        status = read_version(&manifest, release);
    }
    if (status == CORELY_OK)
    {
        status = read_file(&manifest, release);
    }
    if (status == CORELY_OK)
    {
        status = check_signature(&manifest, release, public_key);
    }
    if (status != CORELY_OK)
    {
        memset(release, 0, sizeof(*release));
    }
    return status;
}

static bool part(const char **text, bool last, uint32_t *value)
{
    size_t digits = 0U;
    uint32_t total = 0U;

    while ((**text >= '0') && (**text <= '9'))
    {
        if (digits == DIGITS_MAX)
        {
            return false;
        }
        total = (total * 10U) + (uint32_t)(**text - '0');
        digits++;
        (*text)++;
    }
    bool ended = last ? ((**text == '\0') || (**text == '+')) : (**text == '.');
    if ((digits == 0U) || !ended)
    {
        return false;
    }
    *value = total;
    return true;
}

corely_status_t corely_version_parse(const char *text, corely_version_t *version)
{
    corely_version_t parsed = {0U, 0U, 0U};

    if ((text == NULL) || (version == NULL))
    {
        return CORELY_E_INVALID;
    }
    const char *cursor = text;
    if (!part(&cursor, false, &parsed.major))
    {
        return CORELY_E_INVALID;
    }
    cursor++;
    if (!part(&cursor, false, &parsed.minor))
    {
        return CORELY_E_INVALID;
    }
    cursor++;
    if (!part(&cursor, true, &parsed.patch))
    {
        return CORELY_E_INVALID;
    }
    *version = parsed;
    return CORELY_OK;
}

bool corely_release_newer(const corely_release_t *release, const char *current)
{
    corely_version_t candidate = {0U, 0U, 0U};
    corely_version_t running = {0U, 0U, 0U};

    if ((release == NULL) || (corely_version_parse(release->version, &candidate) != CORELY_OK))
    {
        return false;
    }
    if (corely_version_parse(current, &running) != CORELY_OK)
    {
        memset(&running, 0, sizeof(running));
    }
    if (candidate.major != running.major)
    {
        return candidate.major > running.major;
    }
    if (candidate.minor != running.minor)
    {
        return candidate.minor > running.minor;
    }
    return candidate.patch > running.patch;
}

corely_status_t corely_image_start(corely_image_check_t *check, const corely_release_t *release)
{
    if ((check == NULL) || (release == NULL) || (release->size == 0U))
    {
        return CORELY_E_INVALID;
    }
    memset(check, 0, sizeof(*check));
    memcpy(check->expected, release->sha256, sizeof(check->expected));
    check->size = release->size;
    check->status = corely_sha256_start(&check->hash);
    return check->status;
}

corely_status_t corely_image_write(corely_image_check_t *check, const uint8_t *data, size_t length)
{
    if ((check == NULL) || ((data == NULL) && (length > 0U)))
    {
        return CORELY_E_INVALID;
    }
    if (check->status != CORELY_OK)
    {
        return check->status;
    }
    if (length > (size_t)(check->size - check->received))
    {
        check->status = CORELY_E_TOO_LARGE;
        return check->status;
    }
    check->status = corely_sha256_update(&check->hash, data, length);
    check->received += (uint32_t)length;
    return check->status;
}

corely_status_t corely_image_finish(corely_image_check_t *check)
{
    uint8_t digest[CORELY_SHA256_BYTES];

    if (check == NULL)
    {
        return CORELY_E_INVALID;
    }
    if (check->status != CORELY_OK)
    {
        return check->status;
    }
    check->status = corely_sha256_finish(&check->hash, digest);
    if ((check->status == CORELY_OK) && ((check->received != check->size) ||
                                         (memcmp(digest, check->expected, sizeof(digest)) != 0)))
    {
        check->status = CORELY_E_AUTH;
    }
    if (check->status == CORELY_OK)
    {
        check->status = CORELY_E_STATE;
        return CORELY_OK;
    }
    return check->status;
}

static bool is_version(const corely_trials_t *trials, const char *version)
{
    size_t length = text_length(version, sizeof(trials->version));

    return (length < sizeof(trials->version)) &&
           (memcmp(trials->version, version, length + 1U) == 0);
}

corely_status_t corely_trials_fail(corely_trials_t *trials, const char *version,
                                   int64_t unix_seconds)
{
    if ((trials == NULL) || (version == NULL))
    {
        return CORELY_E_INVALID;
    }
    size_t length = text_length(version, sizeof(trials->version));
    if (length == sizeof(trials->version))
    {
        return CORELY_E_TOO_LARGE;
    }
    if (!is_version(trials, version))
    {
        memset(trials, 0, sizeof(*trials));
        memcpy(trials->version, version, length);
    }
    if (trials->failed < CORELY_TRIALS_MAX)
    {
        trials->failed++;
    }
    trials->failed_at = unix_seconds;
    return CORELY_OK;
}

bool corely_trials_allow(const corely_trials_t *trials, const char *version, int64_t unix_seconds)
{
    if ((trials == NULL) || (version == NULL))
    {
        return false;
    }
    if ((trials->failed == 0U) || (!is_version(trials, version)))
    {
        return true;
    }
    if (trials->failed >= CORELY_TRIALS_MAX)
    {
        return false;
    }
    int64_t wait = (trials->failed == 1U) ? DAY_S : (SECOND_WAIT_DAYS * DAY_S);
    int64_t passed = unix_seconds - trials->failed_at;
    return (passed >= wait) || (passed <= -wait);
}
