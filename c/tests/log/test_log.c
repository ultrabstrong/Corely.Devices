#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "corely/host/os.h"
#include "corely/log.h"
#include "corely/status.h"
#include "unity.h"

#define LINES 8U

typedef struct
{
    int64_t unix_seconds;
    const char *stamp;
} stamp_vector_t;

static const stamp_vector_t stamps[] = {
    {0LL, "1970-01-01T00:00:00Z"},
    {59LL, "1970-01-01T00:00:59Z"},
    {86399LL, "1970-01-01T23:59:59Z"},
    {86400LL, "1970-01-02T00:00:00Z"},
    {951782399LL, "2000-02-28T23:59:59Z"},
    {951782400LL, "2000-02-29T00:00:00Z"},
    {951868800LL, "2000-03-01T00:00:00Z"},
    {4107542400LL, "2100-03-01T00:00:00Z"},
    {1798761599LL, "2026-12-31T23:59:59Z"},
    {253402300799LL, "9999-12-31T23:59:59Z"},
    {5001644873LL, "2128-06-30T09:47:53Z"},
    {66666405716LL, "4082-07-28T22:01:56Z"},
    {104822008970LL, "5291-09-04T16:42:50Z"},
    {105659133838LL, "5318-03-16T15:23:58Z"},
    {11542400190LL, "2335-10-07T14:16:30Z"},
    {105741078261LL, "5320-10-20T01:44:21Z"},
    {66259159781LL, "4069-09-01T10:09:41Z"},
    {199153265482LL, "8280-11-30T15:31:22Z"},
    {150014136522LL, "6723-10-05T17:28:42Z"},
    {17249204558LL, "2516-08-09T13:42:38Z"},
    {86033900171LL, "4696-04-21T17:36:11Z"},
    {21018046773LL, "2636-01-14T10:19:33Z"},
    {251081474804LL, "9926-06-16T14:06:44Z"},
    {114704560594LL, "5604-11-04T01:56:34Z"},
    {142782328011LL, "6494-08-04T05:46:51Z"},
    {117401318473LL, "5690-04-19T13:21:13Z"},
    {194498149330LL, "8133-05-26T23:42:10Z"},
    {169641344881LL, "7345-09-20T11:48:01Z"},
    {22996275649LL, "2698-09-21T14:20:49Z"},
    {167701029213LL, "7284-03-26T03:13:33Z"},
    {30357146133LL, "2931-12-24T20:35:33Z"},
    {158398051353LL, "6989-06-07T18:42:33Z"},
    {17919838919LL, "2537-11-09T13:01:59Z"},
    {77232476459LL, "4417-05-26T09:40:59Z"},
    {127443130774LL, "6008-07-06T05:39:34Z"},
    {152475674229LL, "6801-10-05T17:57:09Z"},
    {220659207890LL, "8962-05-31T00:24:50Z"},
    {65168133967LL, "4035-02-04T19:26:07Z"},
    {247032284764LL, "9798-02-20T23:06:04Z"},
    {74095598273LL, "4317-12-30T22:37:53Z"},
    {20506246583LL, "2619-10-26T19:36:23Z"},
    {50011776916LL, "3554-10-24T00:15:16Z"},
    {106836170841LL, "5355-07-03T18:07:21Z"},
    {2842869365LL, "2060-02-01T13:56:05Z"},
    {155992870283LL, "6913-03-21T00:51:23Z"},
    {66397261940LL, "4074-01-16T19:52:20Z"},
    {149923597080LL, "6720-11-21T19:38:00Z"},
    {113964773687LL, "5581-05-26T17:34:47Z"},
    {62281734044LL, "3943-08-19T09:40:44Z"},
    {94037708104LL, "4949-12-08T09:35:04Z"},
    {129124184122LL, "6061-10-12T20:55:22Z"},
    {24667956431LL, "2751-09-12T18:07:11Z"},
    {149998265626LL, "6723-04-05T00:53:46Z"},
    {30491991025LL, "2936-04-02T13:30:25Z"},
    {247488090212LL, "9812-08-02T11:43:32Z"},
    {108889312948LL, "5420-07-25T23:22:28Z"},
    {113617467390LL, "5570-05-24T23:36:30Z"},
    {77065331239LL, "4412-02-07T20:27:19Z"},
    {123025112260LL, "5868-07-05T18:17:40Z"},
    {134272248398LL, "6224-12-01T22:46:38Z"},
    {248631350838LL, "9848-10-24T16:07:18Z"},
    {3805488260LL, "2090-08-04T00:04:20Z"},
    {130614638304LL, "6109-01-05T11:58:24Z"},
    {4989418625LL, "2128-02-09T21:37:05Z"},
};

static char lines[LINES][CORELY_LOG_LINE_MAX];
static size_t lengths[LINES];
static corely_log_level_t levels[LINES];
static size_t line_count;
static corely_status_t sink_result;
static bool clock_known;
static int64_t clock_seconds;
static corely_log_t logger;
static corely_incident_t incident;
static corely_logger_t net;

static corely_status_t sink(void *context, corely_log_level_t level, const char *line,
                            size_t length)
{
    (void)context;
    if (line_count < LINES)
    {
        memcpy(lines[line_count], line, length + 1U);
        lengths[line_count] = length;
        levels[line_count] = level;
        line_count++;
    }
    return sink_result;
}

static bool wall_clock(void *context, int64_t *unix_seconds)
{
    (void)context;
    *unix_seconds = clock_seconds;
    return clock_known;
}

static corely_log_config_t config(corely_log_level_t level, corely_log_wall_clock_t clock)
{
    corely_log_config_t made = {7U, level, sink, NULL, clock, NULL};
    return made;
}

void setUp(void)
{
    corely_log_config_t made = config(CORELY_LOG_INFO, wall_clock);

    corely_host_os_reset(12345U);
    memset(lines, 0, sizeof(lines));
    line_count = 0U;
    sink_result = CORELY_OK;
    clock_known = false;
    clock_seconds = 0;
    TEST_ASSERT_EQUAL(CORELY_OK, corely_log_init(&logger, &made));
    net.log = &logger;
    net.name = "net";
    TEST_ASSERT_EQUAL(CORELY_OK, corely_incident_init(&incident, &net, "Reports", 0U));
}

void tearDown(void)
{
}

static void test_log_write_formats_boot_uptime_level_name_and_message(void)
{
    corely_log_write(&(corely_logger_t){&logger, "sensors"}, CORELY_LOG_WARNING,
                     "bus %s after %d tries", "stuck", 3);

    TEST_ASSERT_EQUAL_size_t(1U, line_count);
    TEST_ASSERT_EQUAL_STRING("#7 +12.3s WARNING sensors: bus stuck after 3 tries", lines[0]);
    TEST_ASSERT_EQUAL_size_t(strlen(lines[0]), lengths[0]);
    TEST_ASSERT_EQUAL(CORELY_LOG_WARNING, levels[0]);
}

static void test_log_write_puts_the_wall_time_in_front_when_it_is_known(void)
{
    clock_known = true;
    clock_seconds = 1798761599;

    corely_log_write(&(corely_logger_t){&logger, "main"}, CORELY_LOG_ERROR, "done");

    TEST_ASSERT_EQUAL_STRING("2026-12-31T23:59:59Z #7 +12.3s ERROR main: done", lines[0]);
}

static void test_log_write_leaves_out_a_wall_time_it_cannot_format(void)
{
    clock_known = true;
    clock_seconds = -1;

    corely_log_write(&(corely_logger_t){&logger, "main"}, CORELY_LOG_ERROR, "done");

    TEST_ASSERT_EQUAL_STRING("#7 +12.3s ERROR main: done", lines[0]);
}

static void test_log_write_skips_levels_below_the_configured_one(void)
{
    corely_log_write(&(corely_logger_t){&logger, "main"}, CORELY_LOG_DEBUG, "hidden");
    corely_log_write(&(corely_logger_t){&logger, "main"}, CORELY_LOG_INFO, "shown");

    TEST_ASSERT_EQUAL_size_t(1U, line_count);
    TEST_ASSERT_EQUAL_STRING("#7 +12.3s INFO main: shown", lines[0]);
}

static void test_log_write_cuts_a_long_message_and_marks_it(void)
{
    char long_text[CORELY_LOG_LINE_MAX * 2U];

    memset(long_text, 'x', sizeof(long_text) - 1U);
    long_text[sizeof(long_text) - 1U] = '\0';

    corely_log_write(&(corely_logger_t){&logger, "main"}, CORELY_LOG_ERROR, "%s", long_text);

    TEST_ASSERT_EQUAL_size_t(CORELY_LOG_LINE_MAX - 1U, lengths[0]);
    TEST_ASSERT_EQUAL_size_t(CORELY_LOG_LINE_MAX - 1U, strlen(lines[0]));
    TEST_ASSERT_EQUAL_STRING("...", &lines[0][CORELY_LOG_LINE_MAX - 4U]);
    TEST_ASSERT_EQUAL_UINT32(1U, logger.truncated);
}

static void test_log_write_counts_a_line_the_sink_refused(void)
{
    sink_result = CORELY_E_FULL;

    corely_log_write(&(corely_logger_t){&logger, "main"}, CORELY_LOG_ERROR, "lost");

    TEST_ASSERT_EQUAL_UINT32(1U, logger.dropped);
}

static void test_log_write_ignores_a_missing_log_and_fills_in_a_missing_name(void)
{
    corely_log_write(NULL, CORELY_LOG_ERROR, "nothing");
    corely_log_write(&(corely_logger_t){NULL, "main"}, CORELY_LOG_ERROR, "nothing");
    corely_log_write(&(corely_logger_t){&logger, NULL}, CORELY_LOG_ERROR, NULL);

    TEST_ASSERT_EQUAL_size_t(1U, line_count);
    TEST_ASSERT_EQUAL_STRING("#7 +12.3s ERROR : ", lines[0]);
}

static void test_log_init_is_invalid_without_a_log_config_or_sink(void)
{
    corely_log_config_t made = config(CORELY_LOG_INFO, NULL);

    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_log_init(NULL, &made));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_log_init(&logger, NULL));
    made.sink = NULL;
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_log_init(&logger, &made));
}

static void test_log_without_a_wall_clock_writes_no_stamp(void)
{
    corely_log_config_t made = config(CORELY_LOG_INFO, NULL);

    TEST_ASSERT_EQUAL(CORELY_OK, corely_log_init(&logger, &made));
    corely_log_write(&(corely_logger_t){&logger, "main"}, CORELY_LOG_INFO, "up");

    TEST_ASSERT_EQUAL_STRING("#7 +12.3s INFO main: up", lines[0]);
}

static void test_log_level_name_names_each_level(void)
{
    TEST_ASSERT_EQUAL_STRING("DEBUG", corely_log_level_name(CORELY_LOG_DEBUG));
    TEST_ASSERT_EQUAL_STRING("INFO", corely_log_level_name(CORELY_LOG_INFO));
    TEST_ASSERT_EQUAL_STRING("WARNING", corely_log_level_name(CORELY_LOG_WARNING));
    TEST_ASSERT_EQUAL_STRING("ERROR", corely_log_level_name(CORELY_LOG_ERROR));
    TEST_ASSERT_EQUAL_STRING("CRITICAL", corely_log_level_name(CORELY_LOG_CRITICAL));
    TEST_ASSERT_EQUAL_STRING("LEVEL", corely_log_level_name((corely_log_level_t)35));
}

static void test_log_utc_stamp_matches_python_for_each_vector(void)
{
    char stamp[32];

    for (size_t i = 0U; i < (sizeof(stamps) / sizeof(stamps[0])); i++)
    {
        TEST_ASSERT_EQUAL(CORELY_OK,
                          corely_log_utc_stamp(stamps[i].unix_seconds, stamp, sizeof(stamp)));
        TEST_ASSERT_EQUAL_STRING(stamps[i].stamp, stamp);
    }
}

static void test_log_utc_stamp_refuses_times_it_cannot_write(void)
{
    char stamp[32];

    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_log_utc_stamp(-1, stamp, sizeof(stamp)));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_log_utc_stamp(253402300800LL, stamp, sizeof(stamp)));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_log_utc_stamp(0, NULL, sizeof(stamp)));
    TEST_ASSERT_EQUAL(CORELY_E_TOO_LARGE, corely_log_utc_stamp(0, stamp, 20U));
}

static void test_incident_logs_the_first_failure_only(void)
{
    TEST_ASSERT_TRUE(corely_incident_failed(&incident, "timeout"));
    TEST_ASSERT_FALSE(corely_incident_failed(&incident, "timeout"));
    TEST_ASSERT_FALSE(corely_incident_failed(&incident, "refused"));

    TEST_ASSERT_EQUAL_size_t(1U, line_count);
    TEST_ASSERT_EQUAL_STRING("#7 +12.3s WARNING net: Reports failing: timeout", lines[0]);
    TEST_ASSERT_EQUAL_UINT32(3U, incident.count);
}

static void test_incident_logs_the_recovery_once_with_the_count(void)
{
    TEST_ASSERT_FALSE(corely_incident_recovered(&incident));
    TEST_ASSERT_TRUE(corely_incident_failed(&incident, NULL));
    TEST_ASSERT_FALSE(corely_incident_failed(&incident, NULL));

    TEST_ASSERT_TRUE(corely_incident_recovered(&incident));
    TEST_ASSERT_FALSE(corely_incident_recovered(&incident));

    TEST_ASSERT_EQUAL_size_t(2U, line_count);
    TEST_ASSERT_EQUAL_STRING("#7 +12.3s WARNING net: Reports failing: ", lines[0]);
    TEST_ASSERT_EQUAL_STRING("#7 +12.3s INFO net: Reports recovered after 2 failures", lines[1]);
    TEST_ASSERT_EQUAL_UINT32(0U, incident.count);
}

static void test_incident_restored_mid_failure_logs_no_new_failure(void)
{
    TEST_ASSERT_EQUAL(CORELY_OK, corely_incident_init(&incident, &net, "Reports", 4U));

    TEST_ASSERT_FALSE(corely_incident_failed(&incident, "timeout"));
    TEST_ASSERT_TRUE(corely_incident_recovered(&incident));

    TEST_ASSERT_EQUAL_size_t(1U, line_count);
    TEST_ASSERT_EQUAL_STRING("#7 +12.3s INFO net: Reports recovered after 5 failures", lines[0]);
}

static void test_incident_count_stops_at_its_largest_value(void)
{
    TEST_ASSERT_EQUAL(CORELY_OK, corely_incident_init(&incident, &net, "Reports", UINT32_MAX));

    TEST_ASSERT_FALSE(corely_incident_failed(&incident, "timeout"));

    TEST_ASSERT_EQUAL_UINT32(UINT32_MAX, incident.count);
}

static void test_incident_functions_refuse_missing_parts(void)
{
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_incident_init(NULL, &net, "w", 0U));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_incident_init(&incident, NULL, "w", 0U));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_incident_init(&incident, &net, NULL, 0U));
    TEST_ASSERT_FALSE(corely_incident_failed(NULL, "x"));
    TEST_ASSERT_FALSE(corely_incident_recovered(NULL));
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_log_write_formats_boot_uptime_level_name_and_message);
    RUN_TEST(test_log_write_puts_the_wall_time_in_front_when_it_is_known);
    RUN_TEST(test_log_write_leaves_out_a_wall_time_it_cannot_format);
    RUN_TEST(test_log_write_skips_levels_below_the_configured_one);
    RUN_TEST(test_log_write_cuts_a_long_message_and_marks_it);
    RUN_TEST(test_log_write_counts_a_line_the_sink_refused);
    RUN_TEST(test_log_write_ignores_a_missing_log_and_fills_in_a_missing_name);
    RUN_TEST(test_log_init_is_invalid_without_a_log_config_or_sink);
    RUN_TEST(test_log_without_a_wall_clock_writes_no_stamp);
    RUN_TEST(test_log_level_name_names_each_level);
    RUN_TEST(test_log_utc_stamp_matches_python_for_each_vector);
    RUN_TEST(test_log_utc_stamp_refuses_times_it_cannot_write);
    RUN_TEST(test_incident_logs_the_first_failure_only);
    RUN_TEST(test_incident_logs_the_recovery_once_with_the_count);
    RUN_TEST(test_incident_restored_mid_failure_logs_no_new_failure);
    RUN_TEST(test_incident_count_stops_at_its_largest_value);
    RUN_TEST(test_incident_functions_refuse_missing_parts);
    return UNITY_END();
}
