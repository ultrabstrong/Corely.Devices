#include <stdint.h>
#include <string.h>

#include "corely/ao.h"
#include "corely/host/os.h"
#include "corely/port/os.h"
#include "unity.h"

#define QUEUE 4U
#define LOG 64U

enum
{
    SIGNAL_PING = 1,
    SIGNAL_TICK,
    SIGNAL_FORWARD,
    SIGNAL_ECHO,
    SIGNAL_RAISE,
    SIGNAL_LINGER
};

typedef struct
{
    corely_ao_t *forward_to;
    uint16_t signals[LOG];
    uint32_t times[LOG];
    uint8_t first_byte[LOG];
    uint16_t lengths[LOG];
    size_t count;
} probe_t;

static uint16_t order[LOG];
static size_t order_count;

static corely_ao_t low;
static corely_ao_t high;
static corely_event_t low_queue[QUEUE];
static corely_event_t high_queue[QUEUE];
static probe_t low_probe;
static probe_t high_probe;
static corely_ao_timer_t timer;

static void record(void *state, const corely_event_t *event)
{
    probe_t *probe = (probe_t *)state;

    if (probe->count < LOG)
    {
        probe->signals[probe->count] = event->signal;
        probe->times[probe->count] = corely_now_ms();
        probe->first_byte[probe->count] = event->data[0];
        probe->lengths[probe->count] = event->length;
        probe->count++;
    }
    if (order_count < LOG)
    {
        order[order_count] = (probe == &high_probe) ? 2U : 1U;
        order_count++;
    }
    if ((event->signal == SIGNAL_FORWARD) && (probe->forward_to != NULL))
    {
        (void)corely_ao_post(probe->forward_to, SIGNAL_PING, NULL, 0U);
    }
    if (event->signal == SIGNAL_RAISE)
    {
        (void)corely_ao_post(&high, SIGNAL_PING, NULL, 0U);
    }
    if (event->signal == SIGNAL_LINGER)
    {
        corely_os_delay_ms(50U);
    }
    if (event->signal == SIGNAL_ECHO)
    {
        (void)corely_ao_post(&low, SIGNAL_ECHO, NULL, 0U);
    }
}

static corely_ao_config_t config(corely_event_t *queue, probe_t *probe, uint8_t priority)
{
    corely_ao_config_t made = {"probe", priority, NULL, 0U, queue, QUEUE, record, probe};
    return made;
}

static void start_both(void)
{
    corely_ao_config_t low_config = config(low_queue, &low_probe, 1U);
    corely_ao_config_t high_config = config(high_queue, &high_probe, 5U);

    TEST_ASSERT_EQUAL(CORELY_OK, corely_ao_start(&low, &low_config));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_ao_start(&high, &high_config));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_host_os_run());
}

void setUp(void)
{
    corely_host_os_reset(1000U);
    memset(&low, 0, sizeof(low));
    memset(&high, 0, sizeof(high));
    memset(&low_probe, 0, sizeof(low_probe));
    memset(&high_probe, 0, sizeof(high_probe));
    memset(&timer, 0, sizeof(timer));
    order_count = 0U;
    start_both();
}

void tearDown(void)
{
}

static void test_ao_start_is_invalid_for_missing_parts_and_state_for_a_second_start(void)
{
    corely_ao_t other;
    corely_ao_config_t made = config(low_queue, &low_probe, 1U);

    memset(&other, 0, sizeof(other));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_ao_start(NULL, &made));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_ao_start(&other, NULL));
    made.dispatch = NULL;
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_ao_start(&other, &made));
    made = config(NULL, &low_probe, 1U);
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_ao_start(&other, &made));
    made = config(low_queue, &low_probe, 1U);
    made.queue_length = 0U;
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_ao_start(&other, &made));
    made = config(low_queue, &low_probe, 1U);
    TEST_ASSERT_EQUAL(CORELY_E_STATE, corely_ao_start(&low, &made));
}

static void test_ao_post_delivers_events_in_order_with_their_data(void)
{
    uint8_t data[CORELY_EVENT_DATA_MAX];

    memset(data, 0x5A, sizeof(data));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_ao_post(&low, SIGNAL_PING, data, sizeof(data)));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_ao_post(&low, SIGNAL_TICK, NULL, 0U));
    TEST_ASSERT_EQUAL_size_t(0U, low_probe.count);

    TEST_ASSERT_EQUAL(CORELY_OK, corely_host_os_run());

    TEST_ASSERT_EQUAL_size_t(2U, low_probe.count);
    TEST_ASSERT_EQUAL_UINT16(SIGNAL_PING, low_probe.signals[0]);
    TEST_ASSERT_EQUAL_UINT16(CORELY_EVENT_DATA_MAX, low_probe.lengths[0]);
    TEST_ASSERT_EQUAL_HEX8(0x5A, low_probe.first_byte[0]);
    TEST_ASSERT_EQUAL_UINT16(SIGNAL_TICK, low_probe.signals[1]);
    TEST_ASSERT_EQUAL_UINT16(0U, low_probe.lengths[1]);
}

static void test_ao_post_refuses_bad_events(void)
{
    uint8_t data[CORELY_EVENT_DATA_MAX + 1U] = {0};
    corely_ao_t idle;

    memset(&idle, 0, sizeof(idle));
    TEST_ASSERT_EQUAL(CORELY_E_TOO_LARGE, corely_ao_post(&low, SIGNAL_PING, data, sizeof(data)));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_ao_post(&low, SIGNAL_PING, NULL, 1U));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_ao_post(NULL, SIGNAL_PING, NULL, 0U));
    TEST_ASSERT_EQUAL(CORELY_E_STATE, corely_ao_post(&idle, SIGNAL_PING, NULL, 0U));
}

static void test_ao_post_is_full_and_counts_the_drop_for_a_full_queue(void)
{
    for (size_t i = 0U; i < QUEUE; i++)
    {
        TEST_ASSERT_EQUAL(CORELY_OK, corely_ao_post(&low, SIGNAL_PING, NULL, 0U));
    }

    TEST_ASSERT_EQUAL(CORELY_E_FULL, corely_ao_post(&low, SIGNAL_PING, NULL, 0U));
    TEST_ASSERT_EQUAL_UINT32(1U, low.dropped);
    TEST_ASSERT_EQUAL(CORELY_OK, corely_host_os_run());
    TEST_ASSERT_EQUAL_size_t(QUEUE, low_probe.count);
}

static void test_ao_runs_the_higher_priority_object_first(void)
{
    TEST_ASSERT_EQUAL(CORELY_OK, corely_ao_post(&low, SIGNAL_PING, NULL, 0U));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_ao_post(&high, SIGNAL_PING, NULL, 0U));

    TEST_ASSERT_EQUAL(CORELY_OK, corely_host_os_run());

    TEST_ASSERT_EQUAL_size_t(2U, order_count);
    TEST_ASSERT_EQUAL_UINT16(2U, order[0]);
    TEST_ASSERT_EQUAL_UINT16(1U, order[1]);
}

static void test_ao_an_event_posted_while_dispatching_is_handled_in_the_same_run(void)
{
    high_probe.forward_to = &low;
    TEST_ASSERT_EQUAL(CORELY_OK, corely_ao_post(&high, SIGNAL_FORWARD, NULL, 0U));

    TEST_ASSERT_EQUAL(CORELY_OK, corely_host_os_run());

    TEST_ASSERT_EQUAL_size_t(1U, low_probe.count);
    TEST_ASSERT_EQUAL_UINT16(SIGNAL_PING, low_probe.signals[0]);
}

static void test_ao_a_higher_priority_event_runs_before_the_next_lower_one(void)
{
    TEST_ASSERT_EQUAL(CORELY_OK, corely_ao_post(&low, SIGNAL_RAISE, NULL, 0U));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_ao_post(&low, SIGNAL_PING, NULL, 0U));

    TEST_ASSERT_EQUAL(CORELY_OK, corely_host_os_run());

    TEST_ASSERT_EQUAL_size_t(3U, order_count);
    TEST_ASSERT_EQUAL_UINT16(1U, order[0]);
    TEST_ASSERT_EQUAL_UINT16(2U, order[1]);
    TEST_ASSERT_EQUAL_UINT16(1U, order[2]);
}

static void test_ao_timer_fires_once_at_its_delay_and_not_before(void)
{
    TEST_ASSERT_EQUAL(CORELY_OK, corely_ao_timer_init(&timer, &low, SIGNAL_TICK));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_ao_timer_start(&timer, 100U, 0U));

    TEST_ASSERT_EQUAL(CORELY_OK, corely_host_os_advance(99U));
    TEST_ASSERT_EQUAL_size_t(0U, low_probe.count);
    TEST_ASSERT_EQUAL(CORELY_OK, corely_host_os_advance(1U));
    TEST_ASSERT_EQUAL_size_t(1U, low_probe.count);
    TEST_ASSERT_EQUAL_UINT32(1100U, low_probe.times[0]);
    TEST_ASSERT_EQUAL(CORELY_OK, corely_host_os_advance(1000U));
    TEST_ASSERT_EQUAL_size_t(1U, low_probe.count);
}

static void test_ao_timer_repeats_every_period_until_stopped(void)
{
    TEST_ASSERT_EQUAL(CORELY_OK, corely_ao_timer_init(&timer, &low, SIGNAL_TICK));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_ao_timer_start(&timer, 10U, 50U));

    TEST_ASSERT_EQUAL(CORELY_OK, corely_host_os_advance(160U));
    TEST_ASSERT_EQUAL_size_t(4U, low_probe.count);
    TEST_ASSERT_EQUAL_UINT32(1010U, low_probe.times[0]);
    TEST_ASSERT_EQUAL_UINT32(1160U, low_probe.times[3]);

    TEST_ASSERT_EQUAL(CORELY_OK, corely_ao_timer_stop(&timer));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_host_os_advance(500U));
    TEST_ASSERT_EQUAL_size_t(4U, low_probe.count);
    TEST_ASSERT_EQUAL_UINT32(1660U, corely_now_ms());
}

static void test_ao_timer_restart_moves_the_deadline(void)
{
    TEST_ASSERT_EQUAL(CORELY_OK, corely_ao_timer_init(&timer, &low, SIGNAL_TICK));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_ao_timer_start(&timer, 100U, 0U));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_host_os_advance(60U));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_ao_timer_start(&timer, 100U, 0U));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_ao_timer_init(&timer, &low, SIGNAL_TICK));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_ao_timer_start(&timer, 100U, 0U));

    TEST_ASSERT_EQUAL(CORELY_OK, corely_host_os_advance(99U));
    TEST_ASSERT_EQUAL_size_t(0U, low_probe.count);
    TEST_ASSERT_EQUAL(CORELY_OK, corely_host_os_advance(1U));
    TEST_ASSERT_EQUAL_size_t(1U, low_probe.count);
}

static void test_ao_timer_fires_across_the_clock_wrapping(void)
{
    corely_host_os_reset(UINT32_MAX - 20U);
    memset(&low, 0, sizeof(low));
    memset(&high, 0, sizeof(high));
    memset(&low_probe, 0, sizeof(low_probe));
    start_both();
    TEST_ASSERT_EQUAL(CORELY_OK, corely_ao_timer_init(&timer, &low, SIGNAL_TICK));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_ao_timer_start(&timer, 50U, 0U));

    TEST_ASSERT_EQUAL(CORELY_OK, corely_host_os_advance(49U));
    TEST_ASSERT_EQUAL_size_t(0U, low_probe.count);
    TEST_ASSERT_EQUAL(CORELY_OK, corely_host_os_advance(1U));

    TEST_ASSERT_EQUAL_size_t(1U, low_probe.count);
    TEST_ASSERT_EQUAL_UINT32(29U, low_probe.times[0]);
}

static void test_ao_timer_counts_a_tick_it_could_not_post_to_a_full_queue(void)
{
    for (size_t i = 0U; i < QUEUE; i++)
    {
        TEST_ASSERT_EQUAL(CORELY_OK, corely_ao_post(&low, SIGNAL_PING, NULL, 0U));
    }
    TEST_ASSERT_EQUAL(CORELY_OK, corely_ao_timer_init(&timer, &low, SIGNAL_TICK));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_ao_timer_start(&timer, 10U, 0U));

    TEST_ASSERT_EQUAL(CORELY_OK, corely_host_os_advance(10U));

    TEST_ASSERT_EQUAL_UINT32(1U, timer.missed);
    TEST_ASSERT_EQUAL_UINT32(1U, low.dropped);
    TEST_ASSERT_EQUAL_size_t(QUEUE, low_probe.count);
}

static void test_ao_timer_functions_are_invalid_for_missing_parts(void)
{
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_ao_timer_init(NULL, &low, SIGNAL_TICK));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_ao_timer_init(&timer, NULL, SIGNAL_TICK));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_ao_timer_start(NULL, 1U, 0U));
    TEST_ASSERT_EQUAL(CORELY_E_INVALID, corely_ao_timer_stop(NULL));
}

static void test_os_delay_moves_the_clock_and_fires_timers_without_running_objects(void)
{
    TEST_ASSERT_EQUAL(CORELY_OK, corely_ao_timer_init(&timer, &low, SIGNAL_TICK));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_ao_timer_start(&timer, 10U, 0U));

    corely_os_delay_ms(30U);

    TEST_ASSERT_EQUAL_UINT32(1030U, corely_now_ms());
    TEST_ASSERT_EQUAL_size_t(0U, low_probe.count);
    TEST_ASSERT_EQUAL(CORELY_OK, corely_host_os_run());
    TEST_ASSERT_EQUAL_size_t(1U, low_probe.count);
    TEST_ASSERT_EQUAL_UINT32(1030U, low_probe.times[0]);
}

static void test_host_advance_ends_late_when_an_object_lingers_past_the_end(void)
{
    corely_ao_timer_t lingers;

    memset(&lingers, 0, sizeof(lingers));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_ao_timer_init(&lingers, &high, SIGNAL_LINGER));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_ao_timer_start(&lingers, 90U, 0U));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_ao_timer_init(&timer, &low, SIGNAL_TICK));
    TEST_ASSERT_EQUAL(CORELY_OK, corely_ao_timer_start(&timer, 60U, 60U));

    TEST_ASSERT_EQUAL(CORELY_OK, corely_host_os_advance(100U));

    TEST_ASSERT_EQUAL_UINT32(1140U, corely_now_ms());
    TEST_ASSERT_EQUAL_size_t(2U, low_probe.count);
    TEST_ASSERT_EQUAL(CORELY_OK, corely_host_os_advance(40U));
    TEST_ASSERT_EQUAL_size_t(3U, low_probe.count);
    TEST_ASSERT_EQUAL_UINT32(1180U, low_probe.times[2]);
}

static void test_host_run_reports_an_object_that_never_goes_idle(void)
{
    TEST_ASSERT_EQUAL(CORELY_OK, corely_ao_post(&low, SIGNAL_ECHO, NULL, 0U));

    TEST_ASSERT_EQUAL(CORELY_E_STATE, corely_host_os_run());
}

int main(void)
{
    UNITY_BEGIN();
    RUN_TEST(test_ao_start_is_invalid_for_missing_parts_and_state_for_a_second_start);
    RUN_TEST(test_ao_post_delivers_events_in_order_with_their_data);
    RUN_TEST(test_ao_post_refuses_bad_events);
    RUN_TEST(test_ao_post_is_full_and_counts_the_drop_for_a_full_queue);
    RUN_TEST(test_ao_runs_the_higher_priority_object_first);
    RUN_TEST(test_ao_an_event_posted_while_dispatching_is_handled_in_the_same_run);
    RUN_TEST(test_ao_a_higher_priority_event_runs_before_the_next_lower_one);
    RUN_TEST(test_ao_timer_fires_once_at_its_delay_and_not_before);
    RUN_TEST(test_ao_timer_repeats_every_period_until_stopped);
    RUN_TEST(test_ao_timer_restart_moves_the_deadline);
    RUN_TEST(test_ao_timer_fires_across_the_clock_wrapping);
    RUN_TEST(test_ao_timer_counts_a_tick_it_could_not_post_to_a_full_queue);
    RUN_TEST(test_ao_timer_functions_are_invalid_for_missing_parts);
    RUN_TEST(test_os_delay_moves_the_clock_and_fires_timers_without_running_objects);
    RUN_TEST(test_host_advance_ends_late_when_an_object_lingers_past_the_end);
    RUN_TEST(test_host_run_reports_an_object_that_never_goes_idle);
    return UNITY_END();
}
