#include "ttgo_screen.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static uint16_t screen[TTGO_HEIGHT][TTGO_WIDTH];
static FILE *preview;

// Test the same strip boundaries and order as the SPI worker. Optionally
// write consecutive native RGB565 frames for visual checks on a host.
static void render(const ttgo_view_t *view)
{
    uint16_t strip[TTGO_WIDTH * TTGO_ROWS + 2];
    for (unsigned y = 0; y < TTGO_HEIGHT; y += TTGO_ROWS) {
        strip[0] = 123;
        strip[TTGO_WIDTH * TTGO_ROWS + 1] = 456;
        ttgo_render(view, y, strip + 1);
        assert(strip[0] == 123 && strip[TTGO_WIDTH * TTGO_ROWS + 1] == 456);
        memcpy(screen[y], strip + 1, TTGO_WIDTH * TTGO_ROWS * sizeof(uint16_t));
    }
    if (preview) assert(fwrite(screen, sizeof(screen), 1, preview) == 1);
}

static void sample(ttgo_view_t *v)
{
    for (int i = 0; i < TTGO_POINTS; ++i) {
        int peak = (i >= 38 && i < 47) || (i >= 59 && i < 75) || i > 106;
        v->activity[i] = peak ? 42 + (17*i) % 46 : 4 + (7*i) % 12;
        for (int j = 0; j < DETECTOR_BANDS; ++j)
            v->bands[i][j] = (j*7 + i*3) % 14 + (peak ? (19*j + i) % 87 : 0);
    }
}

int main(int argc, char **argv)
{
    if (argc > 1) {
        preview = fopen(argv[1], "wb");
        assert(preview);
    }
    ttgo_view_t v = {.hotspot = "Lolisoft Radar-1A2B", .setup = TTGO_AP, .rssi = -59};
    memset(v.activity, -1, sizeof(v.activity));
    render(&v);
    uint16_t ssid[12][TTGO_WIDTH];
    memcpy(ssid, screen[51], sizeof(ssid));
    memset(v.hotspot, 0, sizeof(v.hotspot));
    v.setup = TTGO_STA;
    strcpy(v.ip, "192.168.10.121");
    v.calibrating = true;
    v.reading.progress = 65;
    v.reading.online = true;
    render(&v);
    assert(memcmp(ssid, screen[51], sizeof(ssid)));
    assert(screen[68][152] != screen[68][153]);
    v.calibrating = false;
    v.reading.calibrated = true;
    v.reading.threshold = 38;
    v.reading.quality = 96;
    v.reading.rate_hz = 20;
    v.channel = 6;
    v.motions = 27;
    v.changes = 3;
    v.history_seconds = 60;
    sample(&v);
    v.reading.motion = true;
    v.reading.activity = 78;
    render(&v);
    uint16_t motion = screen[104][23];
    assert((motion >> 11) > (motion & 31));
    v.page = TTGO_HEAT;
    render(&v);
    assert(screen[42][22] != screen[105][22]);
    assert(screen[42][22] == screen[42][23]);
    v.page = TTGO_STATS;
    render(&v);
    assert(screen[121][221] != screen[121][193]);
    v.page = TTGO_LIVE;
    v.reading.motion = false;
    v.reading.activity = 8;
    for (int i = 95; i < TTGO_POINTS; ++i) v.activity[i] = 8;
    render(&v);
    assert(screen[104][23] != motion);
    v.reading.changed = true;
    render(&v);
    v.reading.gap_reset = true;
    render(&v);
    uint16_t no_data[80][TTGO_WIDTH];
    memcpy(no_data, screen[25], sizeof(no_data));
    v.reading = (detector_reading_t){0};
    render(&v);
    assert(!memcmp(no_data, screen[25], sizeof(no_data)));
    if (preview) assert(fclose(preview) == 0);
    puts("T-Display rendering tests passed");
    return 0;
}
