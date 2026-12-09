#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "corely/fmt.h"
#include "corely/log.h"
#include "corely/port/os.h"
#include "corely/status.h"

#define STAMP_BYTES 21U
#define TRUNCATED_MARK "..."
#define SECONDS_PER_DAY 86400
#define LATEST_UNIX_SECONDS 253402300799

corely_status_t corely_log_init(corely_log_t *log, const corely_log_config_t *config)
{
    if ((log == NULL) || (config == NULL) || (config->sink == NULL))
    {
        return CORELY_E_INVALID;
    }
    log->config = *config;
    log->truncated = 0U;
    log->dropped = 0U;
    log->line[0] = '\0';
    return CORELY_OK;
}

const char *corely_log_level_name(corely_log_level_t level)
{
    switch (level)
    {
        case CORELY_LOG_DEBUG:
            return "DEBUG";
        case CORELY_LOG_INFO:
            return "INFO";
        case CORELY_LOG_WARNING:
            return "WARNING";
        case CORELY_LOG_ERROR:
            return "ERROR";
        case CORELY_LOG_CRITICAL:
            return "CRITICAL";
        default:
            return "LEVEL";
    }
}

corely_status_t corely_log_utc_stamp(int64_t unix_seconds, char *out, size_t capacity)
{
    if ((out == NULL) || (unix_seconds < 0) || (unix_seconds > LATEST_UNIX_SECONDS))
    {
        return CORELY_E_INVALID;
    }
    int64_t days = unix_seconds / SECONDS_PER_DAY;
    int64_t second_of_day = unix_seconds % SECONDS_PER_DAY;
    int64_t shifted = days + 719468;
    int64_t era = shifted / 146097;
    int64_t day_of_era = shifted - (era * 146097);
    int64_t year_of_era =
        (day_of_era - (day_of_era / 1460) + (day_of_era / 36524) - (day_of_era / 146096)) / 365;
    int64_t day_of_year =
        day_of_era - ((365 * year_of_era) + (year_of_era / 4) - (year_of_era / 100));
    int64_t month_index = ((5 * day_of_year) + 2) / 153;
    int64_t day = day_of_year - (((153 * month_index) + 2) / 5) + 1;
    int64_t month = (month_index < 10) ? (month_index + 3) : (month_index - 9);
    int64_t year = year_of_era + (era * 400) + ((month <= 2) ? 1 : 0);

    return corely_fmt(out, capacity, NULL, "%04d-%02d-%02dT%02d:%02d:%02dZ", (int)year, (int)month,
                      (int)day, (int)(second_of_day / 3600), (int)((second_of_day / 60) % 60),
                      (int)(second_of_day % 60));
}

static size_t prefix(corely_log_t *log, corely_log_level_t level, const char *name)
{
    char stamp[STAMP_BYTES];
    int64_t unix_seconds = 0;
    size_t written = 0U;
    uint32_t uptime_ms = corely_now_ms();
    bool known = (log->config.wall_clock != NULL) &&
                 log->config.wall_clock(log->config.clock_context, &unix_seconds) &&
                 (corely_log_utc_stamp(unix_seconds, stamp, sizeof(stamp)) == CORELY_OK);

    if (corely_fmt(log->line, sizeof(log->line), &written, "%s%s#%lu +%lu.%lus %s %s: ",
                   known ? stamp : "", known ? " " : "", (unsigned long)log->config.boot,
                   (unsigned long)(uptime_ms / 1000U), (unsigned long)((uptime_ms % 1000U) / 100U),
                   corely_log_level_name(level), name) != CORELY_OK)
    {
        return 0U;
    }
    return written;
}

static size_t mark_cut(corely_log_t *log)
{
    log->truncated++;
    size_t end = sizeof(log->line) - 1U;
    size_t mark = sizeof(TRUNCATED_MARK) - 1U;
    for (size_t i = 0U; i < mark; i++)
    {
        log->line[end - mark + i] = TRUNCATED_MARK[i];
    }
    log->line[end] = '\0';
    return end;
}

void corely_log_write(const corely_logger_t *logger, corely_log_level_t level, const char *format,
                      ...)
{
    if ((logger == NULL) || (logger->log == NULL) || (logger->log->config.sink == NULL) ||
        (level < logger->log->config.level))
    {
        return;
    }
    corely_log_t *log = logger->log;
    size_t used = prefix(log, level, (logger->name == NULL) ? "" : logger->name);
    size_t written = 0U;
    corely_status_t status = CORELY_OK;
    log->line[used] = '\0';
    if (format != NULL)
    {
        va_list args;
        va_start(args, format);
        status =
            corely_fmt_cut_v(&log->line[used], sizeof(log->line) - used, &written, format, args);
        va_end(args);
    }
    size_t length = (status == CORELY_E_TOO_LARGE) ? mark_cut(log) : (used + written);

    if (log->config.sink(log->config.sink_context, level, log->line, length) != CORELY_OK)
    {
        log->dropped++;
    }
}

corely_status_t corely_incident_init(corely_incident_t *incident, const corely_logger_t *logger,
                                     const char *what, uint32_t count)
{
    if ((incident == NULL) || (logger == NULL) || (what == NULL))
    {
        return CORELY_E_INVALID;
    }
    incident->logger = logger;
    incident->what = what;
    incident->count = count;
    return CORELY_OK;
}

bool corely_incident_failed(corely_incident_t *incident, const char *reason)
{
    if (incident == NULL)
    {
        return false;
    }
    if (incident->count < UINT32_MAX)
    {
        incident->count++;
    }
    if (incident->count != 1U)
    {
        return false;
    }
    corely_log_write(incident->logger, CORELY_LOG_WARNING, "%s failing: %s", incident->what,
                     (reason == NULL) ? "" : reason);
    return true;
}

bool corely_incident_recovered(corely_incident_t *incident)
{
    if ((incident == NULL) || (incident->count == 0U))
    {
        return false;
    }
    corely_log_write(incident->logger, CORELY_LOG_INFO, "%s recovered after %lu failures",
                     incident->what, (unsigned long)incident->count);
    incident->count = 0U;
    return true;
}
