#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "corely/dl_identity.h"
#include "corely/dl_nearby.h"
#include "corely/dl_request.h"
#include "corely/dl_session.h"
#include "corely/dl_setup.h"
#include "corely/dl_text.h"
#include "corely/json.h"
#include "corely/status.h"
#include "monocypher.h"

#define NAME(text) (text), (sizeof(text) - 1U)
#define CHALLENGE_BYTES (DL_NEARBY_CHALLENGE_LENGTH / 2U)
#define ROOT 0U

typedef struct
{
    const char *error;
    const char *code;
} refusal_t;

typedef dl_setup_step_t (*builtin_handler_t)(dl_setup_t *setup, const corely_json_doc_t *message);

typedef struct
{
    const char *name;
    builtin_handler_t handle;
    bool when_locked;
} builtin_t;

static const refusal_t not_an_object = {"not a JSON object", "bad_message"};
static const refusal_t unknown_op = {"unknown op", "unknown_op"};
static const refusal_t is_ending = {"setup mode is ending", "ending"};
static const refusal_t is_locked = {"needs a nearby pass", "locked"};
static const refusal_t needs_button = {"this needs the button held on the device", "button_only"};
static const refusal_t bad_share = {"share must be 32 bytes in Base64", "bad_message"};
static const refusal_t unusable_share = {"share is not usable", "bad_message"};
static const refusal_t share_needs_id = {"a sealed session needs an id", "bad_message"};

static refusal_t refused(const char *error)
{
    refusal_t refusal = {error, "refused"};

    return refusal;
}

static void settle(corely_json_writer_t *writer, corely_status_t status)
{
    if (writer->status == CORELY_OK)
    {
        writer->status = status;
    }
}

static void add_text(corely_json_writer_t *writer, const char *value)
{
    dl_text_t text = dl_text_of(value);

    settle(writer, corely_json_string(writer, text.data, text.length));
}

static void start_answer(dl_setup_t *setup, corely_json_writer_t *writer, bool ok)
{
    const dl_setup_request_t *request = &setup->request;
    char *out = request->has_id ? setup->config.kept : setup->config.loose;

    corely_json_writer_init(writer, out, DL_SETUP_ANSWER_MAX);
    settle(writer, corely_json_begin_object(writer));
    settle(writer, corely_json_key(writer, NAME("op")));
    if (request->op_length > 0U)
    {
        settle(writer, corely_json_string(writer, request->op, request->op_length));
    }
    else
    {
        settle(writer, corely_json_null(writer));
    }
    settle(writer, corely_json_key(writer, NAME("ok")));
    settle(writer, corely_json_bool(writer, ok));
    if (request->has_id)
    {
        settle(writer, corely_json_key(writer, NAME("id")));
        settle(writer, corely_json_int(writer, request->id));
    }
}

static bool end_answer(dl_setup_t *setup, corely_json_writer_t *writer)
{
    size_t length = 0U;

    settle(writer, corely_json_end_object(writer));
    if (corely_json_writer_finish(writer, &length) != CORELY_OK)
    {
        return false;
    }
    setup->answer.data = writer->out;
    setup->answer.length = length;
    if (setup->request.has_id)
    {
        setup->last = setup->request;
        setup->last_length = length;
        setup->has_last = true;
    }
    return true;
}

static dl_setup_step_t refuse(dl_setup_t *setup, refusal_t refusal)
{
    corely_json_writer_t writer;

    start_answer(setup, &writer, false);
    settle(&writer, corely_json_key(&writer, NAME("error")));
    add_text(&writer, refusal.error);
    if (setup->request.has_id)
    {
        settle(&writer, corely_json_key(&writer, NAME("code")));
        add_text(&writer, refusal.code);
    }
    return end_answer(setup, &writer) ? DL_SETUP_ANSWERED : DL_SETUP_NOTHING;
}

static dl_setup_step_t finish_answer(dl_setup_t *setup, corely_json_writer_t *writer)
{
    if (!end_answer(setup, writer))
    {
        if (setup->work.kind == DL_SETUP_WORK_HELLO)
        {
            dl_session_end(&setup->session);
        }
        return refuse(setup, refused("the answer is too long"));
    }
    return DL_SETUP_ANSWERED;
}

static dl_setup_step_t accept(dl_setup_t *setup)
{
    corely_json_writer_t writer;

    start_answer(setup, &writer, true);
    return finish_answer(setup, &writer);
}

static bool read_text(const corely_json_doc_t *message, dl_text_t name, char *out, size_t capacity,
                      size_t *length)
{
    size_t value = 0U;

    return (corely_json_find(message, ROOT, name.data, name.length, &value) == CORELY_OK) &&
           (corely_json_get_string(message, value, out, capacity, length) == CORELY_OK);
}

static corely_status_t renew_challenge(dl_setup_t *setup)
{
    static const char hex[] = "0123456789abcdef";
    uint8_t bytes[CHALLENGE_BYTES];
    const dl_setup_hooks_t *hooks = &setup->config.hooks;

    setup->has_challenge = false;
    corely_status_t status = hooks->random(hooks->context, bytes, sizeof(bytes));
    if (status != CORELY_OK)
    {
        return status;
    }
    for (size_t i = 0U; i < sizeof(bytes); i++)
    {
        setup->challenge[2U * i] = hex[bytes[i] >> 4U];
        setup->challenge[(2U * i) + 1U] = hex[bytes[i] & 0x0FU];
    }
    setup->has_challenge = true;
    return CORELY_OK;
}

static void add_number(corely_json_writer_t *writer, dl_text_t name, uint32_t value)
{
    settle(writer, corely_json_key(writer, name.data, name.length));
    settle(writer, corely_json_int(writer, (int64_t)value));
}

static void add_session(const dl_setup_t *setup, corely_json_writer_t *writer)
{
    settle(writer, corely_json_key(writer, NAME("share")));
    add_text(writer, setup->work.session.share);
    settle(writer, corely_json_key(writer, NAME("session")));
    add_text(writer, setup->work.session.session);
}

static dl_setup_step_t answer_hello(dl_setup_t *setup, bool sealed)
{
    corely_json_writer_t writer;
    const dl_setup_hooks_t *hooks = &setup->config.hooks;

    start_answer(setup, &writer, true);
    settle(&writer, hooks->hello(hooks->context, &writer));
    if (setup->request.has_id)
    {
        add_number(&writer, dl_text_of("link"), sealed ? DL_SESSION_LINK : DL_SETUP_LINK);
    }
    if (sealed)
    {
        add_number(&writer, dl_text_of("max_request"), DL_SESSION_REQUEST_MAX);
        add_number(&writer, dl_text_of("max_reply"), DL_SESSION_REPLY_MAX);
    }
    if (sealed || setup->locked)
    {
        settle(&writer, corely_json_key(&writer, NAME("challenge")));
        settle(&writer, corely_json_string(&writer, setup->challenge, sizeof(setup->challenge)));
    }
    if (sealed)
    {
        add_session(setup, &writer);
    }
    return finish_answer(setup, &writer);
}

static dl_setup_step_t start_session(dl_setup_t *setup, const corely_json_doc_t *message)
{
    const dl_setup_hooks_t *hooks = &setup->config.hooks;
    dl_setup_work_t *work = &setup->work;
    size_t length = 0U;

    if (!setup->request.has_id)
    {
        return refuse(setup, share_needs_id);
    }
    if ((!read_text(message, dl_text_of("share"), work->share, sizeof(work->share), &length)) ||
        (length != sizeof(work->share)))
    {
        return refuse(setup, bad_share);
    }
    if ((renew_challenge(setup) != CORELY_OK) ||
        (hooks->random(hooks->context, work->secret, sizeof(work->secret)) != CORELY_OK))
    {
        return refuse(setup, refused("this device has no random numbers yet"));
    }
    work->kind = DL_SETUP_WORK_HELLO;
    return DL_SETUP_WORKING;
}

static dl_setup_step_t handle_hello(dl_setup_t *setup, const corely_json_doc_t *message)
{
    size_t share = 0U;
    bool offers = corely_json_find(message, ROOT, NAME("share"), &share) == CORELY_OK;

    if (offers && (!setup->session.active))
    {
        return start_session(setup, message);
    }
    if (setup->locked && (renew_challenge(setup) != CORELY_OK))
    {
        return refuse(setup, refused("this device has no random numbers yet"));
    }
    return answer_hello(setup, false);
}

static void read_part(const corely_json_doc_t *pass, size_t object, const char *name,
                      dl_text_t *part, size_t capacity)
{
    dl_text_t key = dl_text_of(name);
    char *out = (char *)part->data;
    size_t value = 0U;
    size_t length = 0U;

    if ((corely_json_find(pass, object, key.data, key.length, &value) == CORELY_OK) &&
        (corely_json_get_string(pass, value, out, capacity, &length) == CORELY_OK))
    {
        part->length = length;
    }
}

static void read_pass(dl_setup_work_t *work, const corely_json_doc_t *message, size_t object)
{
    size_t value = 0U;

    work->pass.mac = (dl_text_t){work->mac, 0U};
    work->pass.challenge = (dl_text_t){work->challenge, 0U};
    work->pass.signature = (dl_text_t){work->signature, 0U};
    read_part(message, object, "mac", &work->pass.mac, sizeof(work->mac));
    read_part(message, object, "challenge", &work->pass.challenge, sizeof(work->challenge));
    read_part(message, object, "signature", &work->pass.signature, sizeof(work->signature));
    work->pass.has_expires =
        (corely_json_find(message, object, NAME("expires"), &value) == CORELY_OK) &&
        (corely_json_get_int64(message, value, &work->pass.expires) == CORELY_OK);
}

static void read_owner(dl_setup_t *setup)
{
    const dl_setup_hooks_t *hooks = &setup->config.hooks;
    dl_nearby_known_t *known = &setup->work.known;

    memset(known, 0, sizeof(*known));
    hooks->owner(hooks->context, known);
    size_t length = (known->key.data == NULL) ? 0U : known->key.length;
    if (length > sizeof(setup->work.key))
    {
        length = sizeof(setup->work.key);
    }
    if (length > 0U)
    {
        memcpy(setup->work.key, known->key.data, length);
    }
    known->key = (dl_text_t){setup->work.key, length};
    known->mac = dl_text_of(setup->config.mac);
    known->challenge =
        (dl_text_t){setup->challenge, setup->has_challenge ? sizeof(setup->challenge) : 0U};
}

static dl_setup_step_t handle_nearby(dl_setup_t *setup, const corely_json_doc_t *message)
{
    size_t object = 0U;

    if ((corely_json_find(message, ROOT, NAME("pass"), &object) != CORELY_OK) ||
        (corely_json_type(message, object) != CORELY_JSON_OBJECT))
    {
        return refuse(setup, refused("pass must be an object"));
    }
    read_pass(&setup->work, message, object);
    read_owner(setup);
    setup->work.kind = DL_SETUP_WORK_NEARBY;
    return DL_SETUP_WORKING;
}

static void tell_changed(dl_setup_t *setup)
{
    const dl_setup_hooks_t *hooks = &setup->config.hooks;

    if (hooks->changed != NULL)
    {
        hooks->changed(hooks->context);
    }
}

static void tell_finished(dl_setup_t *setup, bool cancelled)
{
    const dl_setup_hooks_t *hooks = &setup->config.hooks;

    setup->finished = true;
    if (hooks->finished != NULL)
    {
        hooks->finished(hooks->context, cancelled);
    }
}

static dl_setup_step_t handle_wifi(dl_setup_t *setup, const corely_json_doc_t *message)
{
    char ssid[DL_SETUP_SSID_MAX];
    char password[DL_SETUP_PASSWORD_MAX];
    size_t ssid_length = 0U;
    size_t password_length = 0U;
    dl_setup_staged_t *staged = &setup->staged;

    if ((!read_text(message, dl_text_of("ssid"), ssid, sizeof(ssid), &ssid_length)) ||
        (ssid_length == 0U))
    {
        return refuse(setup, refused("ssid must be 1 to 32 characters"));
    }
    if (!read_text(message, dl_text_of("password"), password, sizeof(password), &password_length))
    {
        return refuse(setup, refused("password must be up to 63 characters"));
    }
    memcpy(staged->ssid, ssid, ssid_length);
    staged->ssid_length = ssid_length;
    if (password_length > 0U)
    {
        memcpy(staged->password, password, password_length);
    }
    staged->password_length = password_length;
    staged->has_wifi = true;
    crypto_wipe(password, sizeof(password));
    tell_changed(setup);
    return accept(setup);
}

static bool same_host(dl_text_t host, const char *allowed)
{
    dl_text_t other = dl_text_of(allowed);

    if (host.length != other.length)
    {
        return false;
    }
    for (size_t i = 0U; i < host.length; i++)
    {
        if (dl_text_lower(host.data[i]) != dl_text_lower(other.data[i]))
        {
            return false;
        }
    }
    return true;
}

static bool is_allowed(const dl_setup_t *setup, dl_text_t host)
{
    for (size_t i = 0U; i < setup->config.host_count; i++)
    {
        if (same_host(host, setup->config.hosts[i]))
        {
            return true;
        }
    }
    return false;
}

static size_t append(dl_setup_t *setup, size_t at, dl_text_t text)
{
    size_t room = DL_SETUP_ERROR_MAX - at;
    size_t length = (text.length < room) ? text.length : room;

    if (length > 0U)
    {
        memcpy(&setup->error[at], text.data, length);
    }
    setup->error[at + length] = '\0';
    return at + length;
}

static refusal_t other_host(dl_setup_t *setup, dl_text_t host)
{
    size_t at = append(setup, 0U, dl_text_of("url must be on "));

    for (size_t i = 0U; i < setup->config.host_count; i++)
    {
        if (i > 0U)
        {
            at = append(setup, at, dl_text_of(", "));
        }
        at = append(setup, at, dl_text_of(setup->config.hosts[i]));
    }
    at = append(setup, at, dl_text_of(", not "));
    (void)append(setup, at, host);
    return refused(setup->error);
}

static bool is_plain(dl_text_t url)
{
    for (size_t i = 0U; i < url.length; i++)
    {
        uint8_t byte = (uint8_t)url.data[i];
        if ((byte <= 0x20U) || (byte >= 0x7FU))
        {
            return false;
        }
    }
    return true;
}

static bool hides_a_host(dl_text_t url, size_t start)
{
    for (size_t i = start; (i < url.length) && (url.data[i] != '/'); i++)
    {
        char symbol = url.data[i];
        if ((symbol == '?') || (symbol == '#') || (symbol == '@') || (symbol == '\\'))
        {
            return true;
        }
    }
    return false;
}

static refusal_t check_url(dl_setup_t *setup, dl_text_t url)
{
    static const char scheme[] = "https://";
    static const refusal_t none = {NULL, NULL};
    char host[DL_SETUP_URL_MAX];
    size_t length = 0U;

    if ((url.length < (sizeof(scheme) - 1U)) ||
        (memcmp(url.data, scheme, sizeof(scheme) - 1U) != 0))
    {
        return refused("url must start with https://");
    }
    if (!is_plain(url))
    {
        return refused("url must hold only plain characters");
    }
    if (setup->config.host_count == 0U)
    {
        return refused("this device takes no API address");
    }
    if (dl_request_authority(host, sizeof(host), url, &length) != CORELY_OK)
    {
        return refused("url is too long");
    }
    dl_text_t named = {host, length};
    if (!is_allowed(setup, named))
    {
        return other_host(setup, named);
    }
    if (hides_a_host(url, sizeof(scheme) - 1U))
    {
        return refused("url host must not hold ?, #, @ or \\");
    }
    return none;
}

static dl_setup_step_t handle_device_url(dl_setup_t *setup, const corely_json_doc_t *message)
{
    char url[DL_SETUP_URL_MAX];
    size_t value = 0U;
    size_t length = 0U;

    if (corely_json_find(message, ROOT, NAME("url"), &value) != CORELY_OK)
    {
        return refuse(setup, refused("url must start with https://"));
    }
    corely_status_t status = corely_json_get_string(message, value, url, sizeof(url) - 1U, &length);
    if (status == CORELY_E_TOO_LARGE)
    {
        return refuse(setup, refused("url is too long"));
    }
    if (status != CORELY_OK)
    {
        return refuse(setup, refused("url must start with https://"));
    }
    dl_text_t text = {url, length};
    refusal_t refusal = check_url(setup, text);
    if (refusal.error != NULL)
    {
        return refuse(setup, refusal);
    }
    if (url[length - 1U] != '/')
    {
        url[length] = '/';
        length++;
    }
    memcpy(setup->staged.url, url, length);
    setup->staged.url_length = length;
    setup->staged.has_url = true;
    tell_changed(setup);
    return accept(setup);
}

static dl_setup_step_t handle_done(dl_setup_t *setup, const corely_json_doc_t *message)
{
    (void)message;
    dl_setup_step_t step = accept(setup);
    tell_finished(setup, false);
    return step;
}

static dl_setup_step_t handle_cancel(dl_setup_t *setup, const corely_json_doc_t *message)
{
    (void)message;
    dl_setup_discard(setup);
    dl_setup_step_t step = accept(setup);
    tell_finished(setup, true);
    return step;
}

static const builtin_t builtins[] = {
    {"hello", handle_hello, true}, {"nearby", handle_nearby, true},
    {"done", handle_done, true},   {"cancel", handle_cancel, true},
    {"wifi", handle_wifi, false},  {"device_url", handle_device_url, false},
};

static const builtin_t *find_builtin(dl_text_t op)
{
    for (size_t i = 0U; i < (sizeof(builtins) / sizeof(builtins[0])); i++)
    {
        if (dl_text_is(op, builtins[i].name))
        {
            return &builtins[i];
        }
    }
    return NULL;
}

static const dl_setup_op_t *find_op(const dl_setup_t *setup, dl_text_t op)
{
    for (size_t i = 0U; i < setup->config.op_count; i++)
    {
        if (dl_text_is(op, setup->config.ops[i].name))
        {
            return &setup->config.ops[i];
        }
    }
    return NULL;
}

static bool is_button_only(const dl_setup_t *setup, dl_text_t op)
{
    for (size_t i = 0U; i < setup->config.button_only_count; i++)
    {
        if (dl_text_is(op, setup->config.button_only[i]))
        {
            return true;
        }
    }
    return false;
}

static dl_setup_step_t run_op(dl_setup_t *setup, const dl_setup_op_t *op,
                              const corely_json_doc_t *message)
{
    corely_json_writer_t writer;

    start_answer(setup, &writer, true);
    const char *error = op->handle(setup->config.hooks.context, message, &writer);
    if (error != NULL)
    {
        return refuse(setup, refused(error));
    }
    return finish_answer(setup, &writer);
}

static dl_setup_step_t dispatch(dl_setup_t *setup, const corely_json_doc_t *message)
{
    dl_text_t name = {setup->request.op, setup->request.op_length};
    const builtin_t *builtin = find_builtin(name);
    const dl_setup_op_t *op = (builtin == NULL) ? find_op(setup, name) : NULL;

    if (setup->ending)
    {
        return refuse(setup, is_ending);
    }
    if ((builtin == NULL) && (op == NULL))
    {
        return refuse(setup, unknown_op);
    }
    if (setup->locked && ((builtin == NULL) || (!builtin->when_locked)))
    {
        return refuse(setup, is_locked);
    }
    if (setup->passed && is_button_only(setup, name))
    {
        return refuse(setup, needs_button);
    }
    return (builtin != NULL) ? builtin->handle(setup, message) : run_op(setup, op, message);
}

static void read_request(dl_setup_request_t *request, const corely_json_doc_t *message)
{
    size_t value = 0U;

    if (!read_text(message, dl_text_of("op"), request->op, sizeof(request->op),
                   &request->op_length))
    {
        request->op_length = 0U;
    }
    request->has_id = (corely_json_find(message, ROOT, NAME("id"), &value) == CORELY_OK) &&
                      (corely_json_get_int64(message, value, &request->id) == CORELY_OK);
}

static bool is_repeat(const dl_setup_t *setup)
{
    const dl_setup_request_t *request = &setup->request;
    const dl_setup_request_t *last = &setup->last;

    return setup->has_last && request->has_id && (request->id == last->id) &&
           (request->op_length == last->op_length) &&
           (memcmp(request->op, last->op, last->op_length) == 0);
}

static void forget(dl_setup_t *setup)
{
    dl_session_end(&setup->session);
    crypto_wipe(&setup->work, sizeof(setup->work));
    setup->work.kind = DL_SETUP_WORK_NONE;
    setup->has_last = false;
}

corely_status_t dl_setup_init(dl_setup_t *setup, const dl_setup_config_t *config)
{
    if ((setup == NULL) || (config == NULL) || (config->hooks.random == NULL) ||
        (config->hooks.hello == NULL) || (config->hooks.owner == NULL) ||
        (config->identity == NULL) || (config->mac == NULL) || (config->tokens == NULL) ||
        (config->kept == NULL) || (config->loose == NULL) ||
        ((config->hosts == NULL) && (config->host_count > 0U)) ||
        ((config->ops == NULL) && (config->op_count > 0U)) ||
        ((config->button_only == NULL) && (config->button_only_count > 0U)))
    {
        return CORELY_E_INVALID;
    }
    memset(setup, 0, sizeof(*setup));
    setup->config = *config;
    forget(setup);
    return CORELY_OK;
}

void dl_setup_begin(dl_setup_t *setup, bool locked)
{
    setup->locked_run = locked;
    setup->locked = locked;
    setup->has_challenge = false;
    setup->passed = false;
    setup->ending = false;
    setup->finished = false;
}

void dl_setup_end(dl_setup_t *setup)
{
    setup->ending = true;
}

void dl_setup_discard(dl_setup_t *setup)
{
    crypto_wipe(&setup->staged, sizeof(setup->staged));
    setup->staged.has_wifi = false;
    setup->staged.has_url = false;
}

void dl_setup_disconnected(dl_setup_t *setup)
{
    if (setup->work.kind == DL_SETUP_WORK_NONE)
    {
        forget(setup);
    }
    else
    {
        setup->work.stale = true;
        setup->has_last = false;
    }
    if (setup->locked_run)
    {
        setup->locked = true;
        setup->has_challenge = false;
        setup->passed = false;
        dl_setup_discard(setup);
    }
}

dl_setup_step_t dl_setup_handle(dl_setup_t *setup, const char *line, size_t length)
{
    corely_json_doc_t message;

    if (setup->work.kind != DL_SETUP_WORK_NONE)
    {
        return DL_SETUP_NOTHING;
    }
    memset(&setup->request, 0, sizeof(setup->request));
    if ((corely_json_parse(&message, line, length, setup->config.tokens, DL_SETUP_TOKENS) !=
         CORELY_OK) ||
        (corely_json_type(&message, ROOT) != CORELY_JSON_OBJECT))
    {
        return refuse(setup, not_an_object);
    }
    read_request(&setup->request, &message);
    if (is_repeat(setup))
    {
        setup->answer = (dl_text_t){setup->config.kept, setup->last_length};
        return DL_SETUP_ANSWERED;
    }
    if (setup->request.has_id)
    {
        setup->has_last = false;
    }
    return dispatch(setup, &message);
}

void dl_setup_work(dl_setup_t *setup)
{
    dl_setup_work_t *work = &setup->work;

    if (work->kind == DL_SETUP_WORK_HELLO)
    {
        dl_session_hello_t hello = {setup->config.identity->seed, work->secret, setup->challenge,
                                    work->share, sizeof(work->share)};
        work->status = dl_session_start(&setup->session, &hello, &work->session);
        crypto_wipe(work->secret, sizeof(work->secret));
    }
    if (work->kind == DL_SETUP_WORK_NEARBY)
    {
        work->result = dl_nearby_check(&work->pass, &work->known);
    }
}

static dl_setup_step_t finish_hello(dl_setup_t *setup)
{
    if (setup->work.status == CORELY_E_REFUSED)
    {
        return refuse(setup, unusable_share);
    }
    if (setup->work.status != CORELY_OK)
    {
        return refuse(setup, bad_share);
    }
    return answer_hello(setup, true);
}

static dl_setup_step_t finish_nearby(dl_setup_t *setup)
{
    if (setup->work.result != DL_NEARBY_OK)
    {
        return refuse(setup, refused(dl_nearby_error(setup->work.result)));
    }
    setup->has_challenge = false;
    setup->locked = false;
    setup->passed = true;
    return accept(setup);
}

dl_setup_step_t dl_setup_finish(dl_setup_t *setup)
{
    dl_setup_step_t step = DL_SETUP_NOTHING;

    if (setup->work.kind == DL_SETUP_WORK_NONE)
    {
        return step;
    }
    if (setup->work.stale)
    {
        forget(setup);
        return step;
    }
    if (setup->ending)
    {
        if (setup->work.kind == DL_SETUP_WORK_HELLO)
        {
            dl_session_end(&setup->session);
        }
        step = refuse(setup, is_ending);
    }
    else if (setup->work.kind == DL_SETUP_WORK_HELLO)
    {
        step = finish_hello(setup);
    }
    else
    {
        step = finish_nearby(setup);
    }
    crypto_wipe(&setup->work, sizeof(setup->work));
    setup->work.kind = DL_SETUP_WORK_NONE;
    return step;
}
