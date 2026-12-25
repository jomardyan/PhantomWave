/* Host regression test. Run from the project root:
 * cc -std=c99 -O2 -Wall -Wextra -Werror -Ifirmware/src tests/activity_log_test.c \
 *    firmware/src/activity_log.c -o activity_log_test && ./activity_log_test */
#include "activity_log.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static void check_event(const activity_log_t *log, unsigned index,
                        const char *type, uint64_t at, uint8_t peak, uint64_t duration)
{
    assert(index < log->event_count);
    const activity_event_t *e = &log->events[index];
    assert(!strcmp(e->type, type) && e->at == at);
    assert(e->peak == peak && e->duration_ms == duration);
    assert(e->id == log->next_id - index);
}

static void test_independent_edges(void)
{
    activity_log_t log = {.event_count=0};
    detector_reading_t r = {.online=false};
    activity_log_update(&log, 0, &r, NULL, false);
    assert(log.event_count == 0 && !log.has_motion);
    activity_log_update(&log, 50, &r, NULL, true);
    r.online = true;
    activity_log_update(&log, 200, &r, NULL, false);
    r.calibrated = true;
    activity_log_update(&log, 12200, &r, NULL, false);
    check_event(&log, 1, "calibrating", 50, 0, 0);
    check_event(&log, 0, "calibrated", 12200, 0, 0);

    r.changed = true;
    r.scene_score = 55;
    activity_log_update(&log, 16200, &r, NULL, false);
    r.scene_score = 62;
    activity_log_update(&log, 16300, &r, "object", false);
    r.motion = true;
    r.scene_score = 100;
    r.activity = 45;
    activity_log_update(&log, 16500, &r, NULL, false);
    r.activity = 82;
    char name[] = "human";
    activity_log_update(&log, 17000, &r, name, false);
    name[0] = 'X';
    assert(!strcmp(log.events[0].match, "human"));
    assert(log.motion_ms == 500 && log.active_ms == 500 && log.has_motion);
    assert(log.last_motion_ms == 17000);
    r.motion = false;
    r.activity = 4;
    r.scene_score = 59;
    activity_log_update(&log, 17300, &r, "object", false);
    assert(log.motion_count == 1 && log.change_count == 1);
    assert(log.motion_ms == 800 && log.active_ms == 0);
    assert(log.event_count == 5 && !strcmp(log.events[1].match, "object"));
    check_event(&log, 0, "idle", 17300, 82, 800);
    check_event(&log, 1, "motion", 16500, 82, 800);
    check_event(&log, 2, "changed", 16200, 62, 1100);
    r.motion = true;
    r.activity = 73;
    activity_log_update(&log, 18500, &r, "human", false);
    r.motion = false;
    r.changed = false;
    activity_log_update(&log, 19600, &r, "ambiguous", false);
    assert(log.event_count == 8 && log.motion_count == 2 && log.change_count == 1);
    assert(log.motion_ms == 1900 && log.active_ms == 0);
    check_event(&log, 0, "restored", 19600, 62, 3400);
    check_event(&log, 1, "idle", 19600, 73, 1100);
    assert(!strcmp(log.events[2].match, "unknown"));
    check_event(&log, 5, "changed", 16200, 62, 3400);
}

static void test_interruptions(void)
{
    activity_log_t log = {.event_count=0};
    detector_reading_t r = {.online=true, .calibrated=true, .motion=true, .changed=true,
                            .activity=76, .scene_score=70};
    activity_log_update(&log, 100, &r, NULL, false);
    activity_log_update(&log, 500, &r, "object", false);
    r = (detector_reading_t){.online=false};
    activity_log_update(&log, 550, &r, NULL, false);
    activity_log_update(&log, 1450, &r, NULL, false);
    assert(log.event_count == 4 && log.motion_ms == 400 && log.active_ms == 0);
    check_event(&log, 0, "no_signal", 550, 0, 0);
    check_event(&log, 1, "changed", 100, 70, 400);
    check_event(&log, 2, "motion", 100, 76, 400);
    assert(log.events[1].interrupted && log.events[2].interrupted);
    activity_log_update(&log, 1550, &r, NULL, true);
    r.online = true;
    activity_log_update(&log, 1650, &r, NULL, true);
    check_event(&log, 0, "recovered", 1650, 0, 1100);
    check_event(&log, 1, "calibrating", 1550, 0, 0);
    r.calibrated = true;
    r.motion = true;
    r.activity = 61;
    activity_log_update(&log, 14000, &r, NULL, false);
    activity_log_update(&log, 14200, &r, NULL, false);
    r = (detector_reading_t){.online=false};
    activity_log_update(&log, 14210, &r, NULL, true);
    check_event(&log, 0, "calibrating", 14210, 0, 0);
    check_event(&log, 1, "motion", 14000, 61, 200);
    assert(log.events[1].interrupted && log.motion_ms == 600);
    assert(log.active_ms == 0 && log.last_motion_ms == 14200);
    for (unsigned i = 0; i < log.event_count; ++i) {
        assert(strcmp(log.events[i].type, "idle"));
        assert(strcmp(log.events[i].type, "restored"));
    }
}

static void test_eviction_and_long_uptime(void)
{
    const uint64_t t = (uint64_t)UINT32_MAX - 100;
    activity_log_t log = {.event_count=0};
    detector_reading_t r = {.online=true, .calibrated=true, .changed=true, .scene_score=71};
    activity_log_update(&log, t, &r, NULL, false);
    for (unsigned i = 0; i < 80; ++i) {
        r.motion = i % 2 == 0;
        r.activity = r.motion ? 75 : 0;
        activity_log_update(&log, t + 200 * i, &r, NULL, false);
    }
    assert(log.event_count == ACTIVITY_LOG_CAPACITY && log.motion_count == 40);
    assert(log.scene_id && log.change_count == 1 && log.motion_ms == 8000);
    r.changed = false;
    activity_log_update(&log, t + 20000, &r, NULL, false);
    check_event(&log, 0, "restored", t + 20000, 71, 20000);
    for (unsigned i = 1; i < ACTIVITY_LOG_CAPACITY; ++i) {
        check_event(&log, i, i%2 ? "idle" : "motion", t + (80-i)*200, 75, 200);
    }
}

static void test_brief_gap(void)
{
    activity_log_t log = {.event_count=0};
    detector_reading_t r = {.online=true, .calibrated=true, .motion=true, .changed=true,
                            .activity=68, .scene_score=70};
    activity_log_update(&log, 10, &r, "human", false);
    activity_log_update(&log, 410, &r, "human", false);
    r.motion = false;
    r.gap_reset = true;
    activity_log_update(&log, 760, &r, NULL, false);
    activity_log_update(&log, 810, &r, NULL, false);
    assert(log.active_ms == 0 && log.motion_ms == 400 && log.event_count == 3);
    assert(log.events[1].interrupted && !strcmp(log.events[1].match, "unknown"));
    r.gap_reset = false;
    activity_log_update(&log, 860, &r, NULL, false);
    assert(log.change_count == 1 && log.event_count == 3 && !log.events[0].interrupted);
    check_event(&log, 0, "changed", 10, 70, 850);
    check_event(&log, 1, "motion", 10, 68, 400);
}

int main(void)
{
    test_independent_edges();
    test_interruptions();
    test_eviction_and_long_uptime();
    test_brief_gap();
    puts("Activity log tests passed.");
    return 0;
}
