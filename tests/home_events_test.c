#include "home_events.h"

#include <assert.h>
#include <stdio.h>

static void check_hold(void)
{
    home_events_t state = {0};
    home_sample_t s = {.linked=true, .valid=true, .hold=5, .at=UINT32_MAX - 1000u};
    home_output_t out = home_events_step(&state, &s, s.at, false, false, true, 70);
    assert(out.valid && !out.motion && !out.occupied);
    s.motion = true;
    out = home_events_step(&state, &s, s.at, false, false, true, 70);
    assert(out.motion && out.occupied);
    s.at += 4600;
    assert(home_events_step(&state, &s, s.at, true, false, true, 70).motion);
    assert(home_events_step(&state, &s, s.at + 500, true, false, true, 70).motion);
    s.motion = false;
    s.at += 4999;
    out = home_events_step(&state, &s, s.at, true, false, true, 70);
    assert(!out.motion && out.occupied);
    assert(!home_events_step(&state, &s, s.at + 1, true, false, true, 70).occupied);
}

static void check_filter(void)
{
    home_events_t state = {0};
    home_sample_t s = {.linked=true, .valid=true, .hold=30, .motion=true};
    assert(home_events_step(&state, &s, 0, true, false, true, 70).occupied);
    home_output_t out = home_events_step(&state, &s, 1, true, true, true, 70);
    assert(out.valid && !out.motion && !out.occupied);
    // A trained filter can accept motion after raw motion has already stopped.
    s.at = 4000;
    s.motion = false;
    s.alert = true;
    out = home_events_step(&state, &s, s.at, true, true, true, 70);
    assert(out.motion && out.occupied);
    s.at += 200;
    s.alert = false;
    out = home_events_step(&state, &s, s.at, true, true, true, 70);
    assert(!out.motion && out.occupied);
    assert(!home_events_step(&state, &s, s.at, true, false, true, 70).occupied);
}

static void check_invalid(void)
{
    for (int reason = 0; reason < 4; ++reason) {
        home_events_t state = {0};
        home_sample_t s = {.linked=true, .valid=true, .motion=true, .hold=120,
                           .activity=100, .changed=true,
                           .at=1000, .slot=2, .gesture_until=5000};
        assert(home_events_step(&state, &s, 2999, true, false, true, 70).strong);
        ++s.serial;
        if (reason == 0) s.linked = false;
        if (reason == 1) s.valid = false;
        if (reason != 2) s.at = 3000;
        if (reason == 3) s.at = 3001;
        home_output_t out = home_events_step(&state, &s, 3000, true, false, true, 70);
        assert(!out.valid && !out.motion && !out.occupied && !out.strong && !out.changed && !out.gesture);
        s.linked = s.valid = true;
        s.motion = false;
        s.at = 3200;
        out = home_events_step(&state, &s, s.at, true, false, true, 70);
        assert(out.valid && !out.occupied && !out.strong && out.changed && !out.gesture);
    }
}

static void check_strong(void)
{
    home_events_t state = {0};
    home_sample_t s = {.linked=true, .valid=true, .hold=30, .activity=100, .changed=true};
    home_output_t out = home_events_step(&state, &s, 0, true, false, true, 70);
    assert(out.changed && !out.strong && !out.motion);
    s.changed = false;
    s.motion = true;
    s.activity = 69;
    out = home_events_step(&state, &s, 0, true, false, true, 70);
    assert(!out.changed && !out.strong && out.motion);
    s.activity = 70;
    assert(home_events_step(&state, &s, 0, true, false, true, 70).strong);
    s.at = 1800;
    assert(home_events_step(&state, &s, 1800, true, false, true, 70).strong);
    assert(home_events_step(&state, &s, 2400, true, false, true, 70).strong);
    s.at = 3799;
    s.motion = false;
    assert(home_events_step(&state, &s, 3799, true, false, true, 70).strong);
    out = home_events_step(&state, &s, 3800, true, false, true, 70);
    assert(!out.strong && !out.motion && out.occupied);

    s.at = 4000;
    s.motion = true;
    assert(home_events_step(&state, &s, 4000, true, false, true, 1).strong);
    out = home_events_step(&state, &s, 4001, true, false, true, 100);
    assert(!out.strong && out.occupied);
    s.activity = 100;
    assert(home_events_step(&state, &s, 4002, true, false, true, 100).strong);
    assert(!home_events_step(&state, &s, 4003, true, true, true, 100).strong);
    s.motion = false;
    s.alert = true;
    assert(home_events_step(&state, &s, 4004, true, true, true, 100).strong);
    assert(!home_events_step(&state, &s, 4005, true, true, true, 0).strong);
    assert(!home_events_step(&state, &s, 4006, true, true, true, 101).strong);
}

static void check_pause(void)
{
    home_events_t state = {0};
    home_sample_t s = {.linked=true, .valid=true, .motion=true, .alert=true, .activity=95,
                       .changed=true, .hold=30, .slot=2, .gesture_until=900};
    home_output_t out = home_events_step(&state, &s, 0, true, true, true, 70);
    assert(out.valid && out.motion && out.strong && out.occupied && out.changed);
    ++s.serial;
    out = home_events_step(&state, &s, 100, true, true, false, 70);
    assert(out.valid && !out.motion && !out.occupied && !out.strong && !out.changed && !out.gesture);
    s.motion = s.alert = s.changed = false;
    s.at = 200;
    out = home_events_step(&state, &s, 200, true, true, true, 70);
    assert(out.valid && !out.motion && !out.occupied && !out.strong && !out.changed && !out.gesture);
    ++s.serial;
    assert(home_events_step(&state, &s, 300, true, true, true, 70).gesture == 2);
}

static void check_gestures(void)
{
    home_events_t state = {0};
    home_sample_t s = {.linked=true, .valid=true, .slot=1, .serial=UINT32_MAX, .gesture_until=900};
    assert(!home_events_step(&state, &s, 10, true, false, true, 70).gesture);
    for (uint8_t slot = 1; slot <= 3; ++slot) {
        s.slot = slot;
        ++s.serial; // Also cover serial rollover.
        assert(home_events_step(&state, &s, 100*slot, true, false, true, 70).gesture == slot);
        assert(!home_events_step(&state, &s, 100*slot + 1, true, false, true, 70).gesture);
    }
    ++s.serial;
    assert(!home_events_step(&state, &s, 500, false, false, true, 70).gesture);
    ++s.serial;
    assert(!home_events_step(&state, &s, 600, true, false, true, 70).gesture);
    assert(!home_events_step(&state, &s, 620, true, false, true, 70).gesture);
    s.slot = 4;
    ++s.serial;
    assert(!home_events_step(&state, &s, 700, true, false, true, 70).gesture);
    s.slot = 1;
    assert(!home_events_step(&state, &s, 800, true, false, true, 70).gesture);
    ++s.serial;
    assert(!home_events_step(&state, &s, 900, true, false, true, 70).gesture);
}

int main(void)
{
    check_hold();
    check_filter();
    check_invalid();
    check_strong();
    check_pause();
    check_gestures();
    puts("Home motion, occupancy, filter, strong peaks, scene, pause and gesture checks passed.");
    return 0;
}
