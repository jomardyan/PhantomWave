#include "oled_screen.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static bool lit(const oled_frame_t *f, int x, int y)
{
    return (f->page[y / 8][x] & (1u << (y % 8))) != 0;
}

static void check_setup(void)
{
    oled_view_t v = {0};
    oled_frame_t setup, next;
    const char *ssid = "Lolisoft Radar-1A2B";
    oled_render(&setup, &v, ssid, "ready");
    oled_render(&next, &v, "Lolisoft Radar-3C4D", "ready");
    assert(!memcmp(setup.page[0], next.page[0], OLED_WIDTH));
    assert(memcmp(setup.page[2], next.page[2], OLED_WIDTH));
    assert(!memcmp(setup.page[4], next.page[4], OLED_WIDTH));
    oled_render(&next, &v, ssid, "failed");
    assert(memcmp(setup.page[0], next.page[0], OLED_WIDTH));
    assert(!memcmp(setup.page[4], next.page[4], OLED_WIDTH));
    strcpy(v.ip, "192.168.0.35");
    oled_render(&next, &v, ssid, "ready");
    assert(!memcmp(&setup, &next, sizeof(setup)));
    oled_render(&next, &v, ssid, "connected");
    oled_render(&setup, &v, NULL, "");
    assert(!memcmp(&setup, &next, sizeof(setup)));
}

static void check_readings(void)
{
    oled_view_t v = {.ip = "222.222.222.222", .rssi = -100, .calibrating = true};
    oled_frame_t frame, idle, motion, changed;
    assert(sizeof(frame) == 360);
    oled_render(&frame, &v, NULL, "");
    assert(!lit(&frame, 3, 28));
    v.reading.online = true;
    v.reading.progress = 50;
    oled_render(&frame, &v, NULL, "");
    assert(lit(&frame, 35, 28) && !lit(&frame, 36, 28));
    // Both ends of the widest possible IP fit on the last page.
    assert(frame.page[4][3] && frame.page[4][67]);
    v.calibrating = false;
    v.reading.calibrated = true;
    v.reading.threshold = 50;
    oled_render(&idle, &v, NULL, "");
    assert(lit(&idle, 36, 25) && lit(&idle, 36, 31));
    v.reading.changed = true;
    oled_render(&changed, &v, NULL, "");
    assert(memcmp(&idle, &changed, sizeof(idle)));
    v.reading.motion = true;
    v.reading.activity = 100;
    oled_render(&motion, &v, NULL, "");
    assert(lit(&motion, 68, 28) && !lit(&motion, 69, 28));
    assert(lit(&idle, 36, 28) && !lit(&motion, 36, 28));
    assert(memcmp(idle.page[0], motion.page[0], OLED_WIDTH));
    assert(memcmp(changed.page[0], motion.page[0], OLED_WIDTH));
    assert(!memcmp(idle.page[4], motion.page[4], OLED_WIDTH));
    v.reading.gap_reset = true;
    oled_render(&frame, &v, NULL, "");
    assert(!lit(&frame, 1, 28) && !lit(&frame, 68, 28));
    assert(memcmp(frame.page[0], idle.page[0], OLED_WIDTH));
    v.reading = (detector_reading_t){0};
    oled_render(&idle, &v, NULL, "");
    assert(!memcmp(&frame, &idle, sizeof(frame)));
    v.ip[0] = 0;
    oled_render(&frame, &v, NULL, "");
    assert(memcmp(frame.page[4], idle.page[4], OLED_WIDTH));
}

static void check_homekit(void)
{
    oled_view_t v = {.ip = "192.168.10.121"};
    oled_frame_t normal, code, next;
    oled_render(&normal, &v, NULL, "");
    strcpy(v.homekit, "0000-0004");
    oled_render(&code, &v, NULL, "");
    // Nine full-width glyphs occupy 44 columns, with a centered dash.
    assert(!code.page[2][13] && code.page[2][14]);
    assert(code.page[2][57] && !code.page[2][58]);
    for (int x = 34; x <= 37; ++x)
        assert(lit(&code, x, 19) && lit(&code, x, 20) && !lit(&code, x, 21));
    assert(memcmp(&normal, &code, sizeof(code)));
    oled_render(&next, &v, "Lolisoft Radar-1A2B", "connected");
    assert(!memcmp(&normal, &next, sizeof(normal)));
    strcpy(v.homekit, "Paired");
    oled_render(&next, &v, NULL, "");
    assert(!memcmp(code.page[0], next.page[0], OLED_WIDTH));
    assert(memcmp(code.page[2], next.page[2], OLED_WIDTH));
    assert(memcmp(code.page[4], next.page[4], OLED_WIDTH));
    v.homekit[0] = 0;
    oled_render(&next, &v, NULL, "");
    assert(!memcmp(&normal, &next, sizeof(normal)));
    v.ip[0] = 0;
    oled_render(&normal, &v, NULL, "");
    strcpy(v.homekit, "2222-2223");
    oled_render(&next, &v, NULL, "");
    assert(!memcmp(&normal, &next, sizeof(normal)));
}

int main(void)
{
    check_setup();
    check_readings();
    check_homekit();
    puts("OLED setup, IP address, calibration, motion, signal loss and HomeKit passed");
    return 0;
}
