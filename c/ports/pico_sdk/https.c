#include "corely/port/https.h"

#include <stdatomic.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "corely/http.h"
#include "corely/pico/radio.h"
#include "corely/port/os.h"
#include "corely/status.h"
#include "lwip/inet.h"
#include "lwip/netdb.h"
#include "lwip/sockets.h"
#include "mbedtls/ctr_drbg.h"
#include "mbedtls/entropy.h"
#include "mbedtls/memory_buffer_alloc.h"
#include "mbedtls/ssl.h"
#include "mbedtls/x509_crt.h"
#include "pico/time.h"

#define ARENA_BYTES 65536U
#define STACK_BYTES 8192U
#define PRIORITY 3U
#define HEAD_BYTES 1024U
#define READ_BYTES 1024U
#define NO_SOCKET (-1)
#define US_PER_SECOND 1000000

static uint8_t arena[ARENA_BYTES] __attribute__((aligned(8)));
static uint8_t stack[STACK_BYTES] __attribute__((aligned(8)));
static char head[HEAD_BYTES];
static uint8_t incoming[READ_BYTES];
static corely_os_task_t worker;
static corely_https_request_t current;
static corely_http_url_t address;
static corely_http_reader_t reader;
static mbedtls_entropy_context entropy;
static mbedtls_ctr_drbg_context randomness;
static mbedtls_x509_crt trusted;
static mbedtls_ssl_config settings;
static mbedtls_ssl_context session;
static absolute_time_t deadline;
static int connection = NO_SOCKET;
static atomic_bool busy;
static bool ready;

static void push_deadline(void)
{
    deadline = make_timeout_time_ms(current.timeout_ms);
}

static bool wait_for(bool to_send)
{
    fd_set waiting;
    int64_t left = absolute_time_diff_us(get_absolute_time(), deadline);

    if (left <= 0)
    {
        return false;
    }
    struct timeval until = {.tv_sec = (time_t)(left / US_PER_SECOND),
                            .tv_usec = (suseconds_t)(left % US_PER_SECOND)};
    FD_ZERO(&waiting);
    FD_SET(connection, &waiting);
    return lwip_select(connection + 1, to_send ? NULL : &waiting, to_send ? &waiting : NULL, NULL,
                       &until) == 1;
}

static int send_bytes(void *context, const unsigned char *data, size_t length)
{
    (void)context;
    if (!wait_for(true))
    {
        return MBEDTLS_ERR_SSL_TIMEOUT;
    }
    ssize_t sent = lwip_send(connection, data, length, MSG_DONTWAIT);
    return (sent > 0) ? (int)sent : MBEDTLS_ERR_SSL_CONN_EOF;
}

static int receive_bytes(void *context, unsigned char *data, size_t length)
{
    (void)context;
    if (!wait_for(false))
    {
        return MBEDTLS_ERR_SSL_TIMEOUT;
    }
    ssize_t received = lwip_recv(connection, data, length, MSG_DONTWAIT);
    return (received > 0) ? (int)received : MBEDTLS_ERR_SSL_CONN_EOF;
}

static corely_status_t explain(int result)
{
    switch (result)
    {
        case MBEDTLS_ERR_SSL_TIMEOUT:
            return CORELY_E_TIMEOUT;
        case MBEDTLS_ERR_SSL_CONN_EOF:
            return CORELY_E_NO_LINK;
        case MBEDTLS_ERR_X509_CERT_VERIFY_FAILED:
            return CORELY_E_AUTH;
        case MBEDTLS_ERR_SSL_ALLOC_FAILED:
            return CORELY_E_FULL;
        default:
            return (result < 0) ? CORELY_E_IO : CORELY_OK;
    }
}

static bool has_connected(void)
{
    int error = 0;
    socklen_t length = sizeof(error);

    return (lwip_getsockopt(connection, SOL_SOCKET, SO_ERROR, &error, &length) == 0) &&
           (error == 0);
}

static corely_status_t connect_to(const struct sockaddr *place, socklen_t length)
{
    int on = 1;

    connection = lwip_socket(AF_INET, SOCK_STREAM, 0);
    if (connection < 0)
    {
        return CORELY_E_FULL;
    }
    (void)lwip_ioctl(connection, (long)FIONBIO, &on);
    (void)lwip_connect(connection, place, length);
    if (!wait_for(true))
    {
        return CORELY_E_TIMEOUT;
    }
    return has_connected() ? CORELY_OK : CORELY_E_NO_LINK;
}

static corely_status_t find_and_connect(void)
{
    const struct addrinfo hints = {.ai_family = AF_INET, .ai_socktype = SOCK_STREAM};
    struct addrinfo *found = NULL;
    struct sockaddr_in place;

    if ((lwip_getaddrinfo(address.host, NULL, &hints, &found) != 0) || (found == NULL))
    {
        return CORELY_E_NO_LINK;
    }
    memcpy(&place, found->ai_addr, sizeof(place));
    lwip_freeaddrinfo(found);
    place.sin_port = lwip_htons(address.port);
    return connect_to((const struct sockaddr *)(const void *)&place, sizeof(place));
}

static corely_status_t secure(void)
{
    int result = mbedtls_ssl_setup(&session, &settings);

    if (result == 0)
    {
        result = mbedtls_ssl_set_hostname(&session, address.host);
    }
    if (result == 0)
    {
        mbedtls_ssl_set_bio(&session, NULL, send_bytes, receive_bytes, NULL);
        result = mbedtls_ssl_handshake(&session);
    }
    return explain(result);
}

static corely_status_t send_all(const uint8_t *data, size_t length)
{
    size_t sent = 0U;

    while (sent < length)
    {
        int result = mbedtls_ssl_write(&session, &data[sent], length - sent);
        if (result <= 0)
        {
            return (result < 0) ? explain(result) : CORELY_E_IO;
        }
        sent += (size_t)result;
    }
    return CORELY_OK;
}

static corely_status_t send_request(void)
{
    size_t length = 0U;
    corely_status_t status = corely_http_head(head, sizeof(head), &length, &current, &address);

    if (status == CORELY_OK)
    {
        status = send_all((const uint8_t *)head, length);
    }
    if ((status == CORELY_OK) && (current.body != NULL))
    {
        status = send_all(current.body, current.body_length);
    }
    return status;
}

static corely_status_t read_answer(void)
{
    corely_status_t status = CORELY_OK;

    corely_http_reader_start(&reader, &current);
    while ((status == CORELY_OK) && !corely_http_reader_done(&reader))
    {
        int result = mbedtls_ssl_read(&session, incoming, sizeof(incoming));
        if (result == MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY)
        {
            return corely_http_reader_close(&reader);
        }
        if (result <= 0)
        {
            return (result < 0) ? explain(result) : CORELY_E_NO_LINK;
        }
        status = corely_http_reader_feed(&reader, incoming, (size_t)result);
        if (current.sink != NULL)
        {
            push_deadline();
        }
    }
    return status;
}

static corely_status_t converse(void)
{
    corely_status_t status = find_and_connect();

    if (status == CORELY_OK)
    {
        status = secure();
    }
    if (status == CORELY_OK)
    {
        status = send_request();
    }
    if (status == CORELY_OK)
    {
        status = read_answer();
    }
    return status;
}

static void hang_up(bool politely)
{
    if (politely)
    {
        (void)mbedtls_ssl_close_notify(&session);
    }
    mbedtls_ssl_free(&session);
    mbedtls_ssl_init(&session);
    if (connection >= 0)
    {
        (void)lwip_close(connection);
    }
    connection = NO_SOCKET;
}

static void work(void *argument)
{
    corely_https_result_t result = {.status = CORELY_OK};

    (void)argument;
    if (!atomic_load(&busy))
    {
        return;
    }
    push_deadline();
    result.status = converse();
    hang_up(result.status == CORELY_OK);
    if (result.status == CORELY_OK)
    {
        result.code = reader.code;
        result.length = reader.length;
    }
    corely_https_callback_t callback = current.callback;
    void *context = current.context;
    atomic_store(&busy, false);
    callback(context, &result);
}

static corely_status_t prepare(const char *roots, size_t length)
{
    mbedtls_memory_buffer_alloc_init(arena, sizeof(arena));
    mbedtls_entropy_init(&entropy);
    mbedtls_ctr_drbg_init(&randomness);
    mbedtls_x509_crt_init(&trusted);
    mbedtls_ssl_config_init(&settings);
    mbedtls_ssl_init(&session);
    if (mbedtls_x509_crt_parse(&trusted, (const unsigned char *)roots, length) != 0)
    {
        return CORELY_E_INVALID;
    }
    if ((mbedtls_ctr_drbg_seed(&randomness, mbedtls_entropy_func, &entropy, NULL, 0U) != 0) ||
        (mbedtls_ssl_config_defaults(&settings, MBEDTLS_SSL_IS_CLIENT, MBEDTLS_SSL_TRANSPORT_STREAM,
                                     MBEDTLS_SSL_PRESET_DEFAULT) != 0))
    {
        return CORELY_E_IO;
    }
    mbedtls_ssl_conf_authmode(&settings, MBEDTLS_SSL_VERIFY_REQUIRED);
    mbedtls_ssl_conf_ca_chain(&settings, &trusted, NULL);
    mbedtls_ssl_conf_rng(&settings, mbedtls_ctr_drbg_random, &randomness);
    return CORELY_OK;
}

corely_status_t corely_https_init(const char *roots, size_t length)
{
    const corely_os_task_config_t config = {.name = "https",
                                            .priority = PRIORITY,
                                            .stack = stack,
                                            .stack_bytes = sizeof(stack),
                                            .entry = work};

    if ((roots == NULL) || (length == 0U))
    {
        return CORELY_E_INVALID;
    }
    if (ready)
    {
        return CORELY_E_STATE;
    }
    corely_status_t status = prepare(roots, length);
    if (status == CORELY_OK)
    {
        status = corely_os_task_start(&worker, &config);
    }
    ready = status == CORELY_OK;
    return status;
}

corely_status_t corely_https_start(const corely_https_request_t *request)
{
    bool idle = false;

    if ((request == NULL) || (request->method == NULL) || (request->url == NULL) ||
        (request->callback == NULL) || (request->timeout_ms == 0U) ||
        ((request->out == NULL) && (request->sink == NULL)))
    {
        return CORELY_E_INVALID;
    }
    if (!ready || !corely_pico_radio_ready() || !atomic_compare_exchange_strong(&busy, &idle, true))
    {
        return CORELY_E_STATE;
    }
    current = *request;
    corely_status_t status = corely_http_url(&address, current.url);
    if (status != CORELY_OK)
    {
        atomic_store(&busy, false);
        return status;
    }
    return corely_os_task_wake(&worker);
}
