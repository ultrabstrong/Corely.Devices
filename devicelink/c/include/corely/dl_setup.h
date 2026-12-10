#ifndef CORELY_DL_SETUP_H
#define CORELY_DL_SETUP_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "corely/dl_identity.h"
#include "corely/dl_nearby.h"
#include "corely/dl_session.h"
#include "corely/dl_text.h"
#include "corely/json.h"
#include "corely/status.h"

#define DL_SETUP_LINK 2U
#define DL_SETUP_TOKENS 256U
#define DL_SETUP_ANSWER_MAX DL_SESSION_REPLY_MAX
#define DL_SETUP_OP_MAX 32U
#define DL_SETUP_SSID_MAX 32U
#define DL_SETUP_PASSWORD_MAX 63U
#define DL_SETUP_URL_MAX 255U
#define DL_SETUP_ERROR_MAX 255U

typedef enum
{
    DL_SETUP_NOTHING,
    DL_SETUP_ANSWERED,
    DL_SETUP_WORKING
} dl_setup_step_t;

typedef const char *(*dl_setup_handler_t)(void *context, const corely_json_doc_t *message,
                                          corely_json_writer_t *answer);

typedef struct
{
    const char *name;
    dl_setup_handler_t handle;
} dl_setup_op_t;

typedef struct
{
    void *context;
    corely_status_t (*random)(void *context, uint8_t *out, size_t length);
    corely_status_t (*hello)(void *context, corely_json_writer_t *answer);
    void (*owner)(void *context, dl_nearby_known_t *known);
    void (*changed)(void *context);
    void (*finished)(void *context, bool cancelled);
} dl_setup_hooks_t;

typedef struct
{
    dl_setup_hooks_t hooks;
    const dl_identity_t *identity;
    const char *mac;
    const char *const *hosts;
    size_t host_count;
    const char *const *button_only;
    size_t button_only_count;
    const dl_setup_op_t *ops;
    size_t op_count;
    corely_json_token_t *tokens;
    char *kept;
    char *loose;
} dl_setup_config_t;

typedef struct
{
    char ssid[DL_SETUP_SSID_MAX];
    size_t ssid_length;
    char password[DL_SETUP_PASSWORD_MAX];
    size_t password_length;
    char url[DL_SETUP_URL_MAX];
    size_t url_length;
    bool has_wifi;
    bool has_url;
} dl_setup_staged_t;

typedef struct
{
    char op[DL_SETUP_OP_MAX];
    size_t op_length;
    int64_t id;
    bool has_id;
} dl_setup_request_t;

typedef enum
{
    DL_SETUP_WORK_NONE,
    DL_SETUP_WORK_HELLO,
    DL_SETUP_WORK_NEARBY
} dl_setup_work_kind_t;

typedef struct
{
    dl_setup_work_kind_t kind;
    bool stale;
    uint8_t secret[DL_SESSION_KEY_BYTES];
    char share[DL_SESSION_SHARE_LENGTH];
    dl_session_answer_t session;
    corely_status_t status;
    char mac[DL_NEARBY_MAC_LENGTH];
    char challenge[DL_NEARBY_CHALLENGE_LENGTH];
    char signature[DL_SESSION_SIGNATURE_LENGTH];
    char key[DL_IDENTITY_KEY_LENGTH];
    dl_nearby_pass_t pass;
    dl_nearby_known_t known;
    dl_nearby_result_t result;
} dl_setup_work_t;

typedef struct
{
    dl_setup_config_t config;
    dl_session_t session;
    dl_setup_staged_t staged;
    dl_setup_request_t request;
    dl_setup_request_t last;
    size_t last_length;
    bool has_last;
    dl_text_t answer;
    dl_setup_work_t work;
    char challenge[DL_NEARBY_CHALLENGE_LENGTH];
    bool has_challenge;
    bool locked_run;
    bool locked;
    bool passed;
    bool ending;
    bool finished;
    char error[DL_SETUP_ERROR_MAX + 1U];
} dl_setup_t;

CORELY_MUST_CHECK corely_status_t dl_setup_init(dl_setup_t *setup, const dl_setup_config_t *config);

void dl_setup_begin(dl_setup_t *setup, bool locked);

void dl_setup_end(dl_setup_t *setup);

void dl_setup_disconnected(dl_setup_t *setup);

void dl_setup_discard(dl_setup_t *setup);

dl_setup_step_t dl_setup_handle(dl_setup_t *setup, const char *line, size_t length);

void dl_setup_work(dl_setup_t *setup);

dl_setup_step_t dl_setup_finish(dl_setup_t *setup);

#endif
