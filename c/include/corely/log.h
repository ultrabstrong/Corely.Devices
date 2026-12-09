#ifndef CORELY_LOG_H
#define CORELY_LOG_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "corely/fmt.h"
#include "corely/status.h"

#define CORELY_LOG_LINE_MAX 192U

typedef enum
{
    CORELY_LOG_DEBUG = 10,
    CORELY_LOG_INFO = 20,
    CORELY_LOG_WARNING = 30,
    CORELY_LOG_ERROR = 40,
    CORELY_LOG_CRITICAL = 50
} corely_log_level_t;

typedef corely_status_t (*corely_log_sink_t)(void *context, corely_log_level_t level,
                                             const char *line, size_t length);

typedef bool (*corely_log_wall_clock_t)(void *context, int64_t *unix_seconds);

typedef struct
{
    uint32_t boot;
    corely_log_level_t level;
    corely_log_sink_t sink;
    void *sink_context;
    corely_log_wall_clock_t wall_clock;
    void *clock_context;
} corely_log_config_t;

typedef struct
{
    corely_log_config_t config;
    uint32_t truncated;
    uint32_t dropped;
    char line[CORELY_LOG_LINE_MAX];
} corely_log_t;

typedef struct
{
    corely_log_t *log;
    const char *name;
} corely_logger_t;

typedef struct
{
    const corely_logger_t *logger;
    const char *what;
    uint32_t count;
} corely_incident_t;

CORELY_MUST_CHECK corely_status_t corely_log_init(corely_log_t *log,
                                                  const corely_log_config_t *config);

void corely_log_write(const corely_logger_t *logger, corely_log_level_t level, const char *format,
                      ...) CORELY_PRINTF_LIKE(3, 4);

const char *corely_log_level_name(corely_log_level_t level);

CORELY_MUST_CHECK corely_status_t corely_log_utc_stamp(int64_t unix_seconds, char *out,
                                                       size_t capacity);

CORELY_MUST_CHECK corely_status_t corely_incident_init(corely_incident_t *incident,
                                                       const corely_logger_t *logger,
                                                       const char *what, uint32_t count);

bool corely_incident_failed(corely_incident_t *incident, const char *reason);

bool corely_incident_recovered(corely_incident_t *incident);

#endif
