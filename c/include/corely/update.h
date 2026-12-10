#ifndef CORELY_UPDATE_H
#define CORELY_UPDATE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "corely/port/sha256.h"
#include "corely/sign.h"
#include "corely/status.h"

#define CORELY_UPDATE_VERSION_MAX 32U
#define CORELY_UPDATE_PATH_MAX 64U
#define CORELY_TRIALS_MAX 3U

typedef struct
{
    uint32_t major;
    uint32_t minor;
    uint32_t patch;
} corely_version_t;

typedef struct
{
    char version[CORELY_UPDATE_VERSION_MAX + 1U];
    char path[CORELY_UPDATE_PATH_MAX + 1U];
    uint32_t size;
    uint8_t sha256[CORELY_SHA256_BYTES];
} corely_release_t;

typedef struct
{
    corely_sha256_t hash;
    uint8_t expected[CORELY_SHA256_BYTES];
    uint32_t size;
    uint32_t received;
    corely_status_t status;
} corely_image_check_t;

typedef struct
{
    char version[CORELY_UPDATE_VERSION_MAX + 1U];
    uint8_t failed;
    int64_t failed_at;
} corely_trials_t;

CORELY_MUST_CHECK corely_status_t
corely_release_parse(corely_release_t *release, const char *text, size_t length,
                     const uint8_t public_key[CORELY_SIGN_PUBLIC_BYTES]);

CORELY_MUST_CHECK corely_status_t corely_version_parse(const char *text, corely_version_t *version);

bool corely_release_newer(const corely_release_t *release, const char *current);

CORELY_MUST_CHECK corely_status_t corely_image_start(corely_image_check_t *check,
                                                     const corely_release_t *release);

CORELY_MUST_CHECK corely_status_t corely_image_write(corely_image_check_t *check,
                                                     const uint8_t *data, size_t length);

CORELY_MUST_CHECK corely_status_t corely_image_finish(corely_image_check_t *check);

CORELY_MUST_CHECK corely_status_t corely_trials_fail(corely_trials_t *trials, const char *version,
                                                     int64_t unix_seconds);

bool corely_trials_allow(const corely_trials_t *trials, const char *version, int64_t unix_seconds);

#endif
