#include "ttgo_screen.h"
#include "ttgo_font.h"

#include <stdio.h>

// RGB565 colors, shared by the graph, heatmap and live state indicator.
#define RGB(r,g,b) ((((r) >> 3) << 11) | (((g) >> 2) << 5) | ((b) >> 3))
enum {
    BG = RGB(6,14,24), PANEL = RGB(15,30,44), RULE = RGB(36,56,74),
    WHITE = RGB(242,249,255), MUTED = RGB(155,182,204), CYAN = RGB(68,207,250),
    GREEN = RGB(47,232,153), RED = RGB(255,73,91), AMBER = RGB(255,163,48),
    PURPLE = RGB(193,135,255)
};

typedef struct {
    int y;
    uint16_t *pixels;
} strip_t;

static uint16_t blend(unsigned left, unsigned right, unsigned n, unsigned total)
{
    unsigned m = total - n;
    unsigned r = ((left >> 11) * m + (right >> 11) * n) / total;
    unsigned g = (((left >> 5) & 63) * m + ((right >> 5) & 63) * n) / total;
    unsigned b = ((left & 31) * m + (right & 31) * n) / total;
    return (r << 11) | (g << 5) | b;
}

static uint16_t heat(unsigned value)
{
    static const uint16_t ramp[] = {PANEL, RGB(31,83,187), CYAN, GREEN, AMBER, RED};
    if (value >= 100) return RED;
    unsigned i = value / 20;
    return blend(ramp[i], ramp[i + 1], value % 20, 20);
}

static void rect(strip_t s, int x, int y, int w, int h, uint16_t color)
{
    int bottom = y + h, right = x + w;
    if (y < s.y) y = s.y;
    if (bottom > s.y + TTGO_ROWS) bottom = s.y + TTGO_ROWS;
    if (x < 0) x = 0;
    if (right > TTGO_WIDTH) right = TTGO_WIDTH;
    for (int j = y; j < bottom; ++j)
        for (int i = x; i < right; ++i)
            s.pixels[(j - s.y) * TTGO_WIDTH + i] = color;
}

static void label(strip_t s, int x, int y, const char *text, bool large, uint16_t color)
{
    int h = large ? 22 : 12;
    if (y >= s.y + TTGO_ROWS || y + h <= s.y) return;
    for (; *text; ++text) {
        int w = ttgo_glyph_width(*text, large);
        for (int j = y < s.y ? s.y - y : 0; j < h && y + j < s.y + TTGO_ROWS; ++j) {
            for (int i = 0; i < w; ++i) {
                if ((unsigned)(x + i) >= TTGO_WIDTH) continue;
                unsigned coverage = ttgo_coverage(*text, large, i, j);
                if (coverage) {
                    uint16_t *p = s.pixels + (y + j - s.y) * TTGO_WIDTH + x + i;
                    *p = coverage == 3 ? color : blend(*p, color, coverage, 3);
                }
            }
        }
        x += w;
    }
}

static void right_label(strip_t s, int y, const char *text, bool large, uint16_t color)
{
    label(s, TTGO_WIDTH - 9 - ttgo_text_width(text, large), y, text, large, color);
}

static void header(strip_t s, const ttgo_view_t *v, bool homekit)
{
    if (s.y >= 25) return;
    const char *titles[] = {"WiFi Radar", "24 CSI bands", "Statistics"};
    for (int i = 0; i < 5; ++i) {
        int height = (int[]){5,9,15,7,11}[i];
        rect(s, 9 + 3*i, 12 - height/2, 2, height, CYAN);
    }
    label(s, 29, 8, homekit ? "Apple Home" : titles[v->page], false, WHITE);
    if (v->setup != TTGO_STA) right_label(s, 8, "WI-FI SETUP", false, CYAN);
    else if (!v->ip[0]) right_label(s, 8, "OFFLINE", false, AMBER);
    else {
        char value[16];
        snprintf(value, sizeof(value), "%d dBm", v->rssi);
        right_label(s, 8, value, false, MUTED);
        int x = 210 - ttgo_text_width(value, false);
        for (int i = 0; i < 4; ++i) {
            int h = 3 + i * 3;
            rect(s, x + 4*i, 18 - h, 3, h, v->rssi >= -90 + 10*i ? GREEN : RULE);
        }
    }
    rect(s, 0, 24, TTGO_WIDTH, 1, RULE);
}

static void centered(strip_t s, int y, const char *text, bool large, uint16_t color)
{
    label(s, (TTGO_WIDTH - ttgo_text_width(text, large)) / 2, y, text, large, color);
}

static void homekit_screen(strip_t s, const char *text)
{
    bool code = text[0] >= '0' && text[0] <= '9';
    centered(s, 36, code ? "Accessory setup code" : "Motion sensor", false, MUTED);
    rect(s, 16, 55, 208, 38, PANEL);
    centered(s, 64, text, true, code ? WHITE : GREEN);
    centered(s, 106, code ? "Home app  +  Add Accessory" : "WiFi Radar", false, CYAN);
}

static void footer(strip_t s, const ttgo_view_t *v)
{
    rect(s, 0, 111, TTGO_WIDTH, 24, PANEL);
    const char *ip = v->setup != TTGO_STA ? "192.168.4.1" : v->ip;
    if (ip[0]) {
        label(s, 9, 118, "IP", false, CYAN);
        label(s, 29, 118, ip, false, WHITE);
    } else label(s, 9, 118, "Hold BOOT 4 s for setup", false, MUTED);
    for (int i = 0; i < TTGO_PAGES; ++i)
        rect(s, 192 + i*14, 121, 10, 4, (int)v->page == i ? CYAN : RULE);
}

static void setup_screen(strip_t s, const ttgo_view_t *v)
{
    const char *step = v->setup == TTGO_FAILED ? "Try again" :
                       v->setup == TTGO_JOIN ? "Connecting..." : "Join this network";
    for (int i = 0; i < 2; ++i) {
        int y = 33 + 46*i;
        rect(s, 10, y, 22, 22, PANEL);
        label(s, 17, y + 6, i ? "2" : "1", false, CYAN);
    }
    label(s, 42, 33, step, false, v->setup == TTGO_FAILED ? RED : MUTED);
    label(s, 42, 51, v->hotspot, false, WHITE);
    rect(s, 42, 70, 187, 1, RULE);
    label(s, 42, 79, "Open in browser", false, MUTED);
    label(s, 41, 97, "192.168.4.1", true, GREEN);
}

static void graph(strip_t s, const ttgo_view_t *v, uint16_t color)
{
    if (s.y + TTGO_ROWS <= 61 || s.y > 105) return;
    uint16_t fill = blend(BG, color, 1, 4);
    for (int y = 61; y <= 105; y += 22) rect(s, 0, y, TTGO_WIDTH, 1, RULE);
    for (int x = 60; x < TTGO_WIDTH; x += 60) rect(s, x, 61, 1, 45, RULE);
    int last = -1;
    for (int i = 0; i < TTGO_POINTS; ++i) {
        int value = v->activity[i];
        if (value < 0) {
            last = -1;
            continue;
        }
        int y = 105 - (value * 44 + 50) / 100;
        rect(s, 2*i, y, 2, 106 - y, fill);
        if (last >= 0 && last != y) {
            int top = last < y ? last : y;
            rect(s, 2*i, top, 1, (last > y ? last : y) - top + 1, color);
        }
        rect(s, 2*i, y - 1, 2, 2, color);
        last = y;
    }
    int threshold = 105 - (v->reading.threshold * 44 + 50) / 100;
    for (int x = 0; x < TTGO_WIDTH; x += 8) rect(s, x, threshold, 4, 1, AMBER);
}

static void live(strip_t s, const ttgo_view_t *v)
{
    const detector_reading_t *r = &v->reading;
    char value[16];
    if (v->setup != TTGO_STA) {
        setup_screen(s, v);
        return;
    }
    if (!v->ip[0] || r->gap_reset || (!r->online && !v->calibrating)) {
        label(s, 9, 42, v->ip[0] ? "NO CSI" : "CONNECTING", true, AMBER);
        label(s, 10, 76, v->ip[0] ? "Waiting for signal samples" : "Waiting for Wi-Fi", false, WHITE);
    } else if (!r->calibrated) {
        label(s, 9, 36, "CALIBRATION", true, PURPLE);
        snprintf(value, sizeof(value), "%u%%", r->progress);
        right_label(s, 41, value, false, WHITE);
        rect(s, 10, 67, 220, 8, RULE);
        rect(s, 10, 67, 220 * r->progress / 100, 8, PURPLE);
        label(s, 10, 88, "Keep the room still", false, MUTED);
    } else {
        uint16_t color = r->motion ? RED : r->changed ? AMBER : GREEN;
        label(s, 9, 34, r->motion ? "MOTION" : r->changed ? "CHANGE" : "QUIET", true, color);
        snprintf(value, sizeof(value), "%u", r->activity);
        right_label(s, 34, value, true, WHITE);
        graph(s, v, color);
    }
    footer(s, v);
}

static void heatmap(strip_t s, const ttgo_view_t *v)
{
    if (s.y < 42) {
        char span[16];
        snprintf(span, sizeof(span), "%lu s", (unsigned long)v->history_seconds);
        label(s, 9, 29, span, false, MUTED);
        label(s, 98, 29, "Low", false, MUTED);
        for (int i = 0; i < 64; ++i) rect(s, 129 + i, 31, 1, 5, heat(i*100/63));
        right_label(s, 29, "High", false, MUTED);
    }
    for (int b = 0; b < DETECTOR_BANDS; ++b) {
        int y = 42 + (b * 66) / DETECTOR_BANDS;
        int end = 42 + ((b + 1) * 66) / DETECTOR_BANDS;
        if (end <= s.y || y >= s.y + TTGO_ROWS) continue;
        for (int i = 0; i < TTGO_POINTS; ++i) {
            if (v->activity[i] >= 0) rect(s, 2*i, y, 2, end - y, heat(v->bands[i][b]));
        }
    }
    if (v->activity[TTGO_POINTS - 1] < 0) {
        rect(s, 48, 63, 144, 23, BG);
        label(s, 57, 70, "No current samples", false, MUTED);
    }
    footer(s, v);
}

static void statistics(strip_t s, const ttgo_view_t *v)
{
    char value[32];
    rect(s, 119, 33, 1, 68, RULE);
    label(s, 9, 36, "Motion events", false, MUTED);
    label(s, 130, 36, "Changes", false, MUTED);
    snprintf(value, sizeof(value), "%lu", (unsigned long)v->motions);
    label(s, 9, 55, value, ttgo_text_width(value, true) < 108, WHITE);
    snprintf(value, sizeof(value), "%lu", (unsigned long)v->changes);
    label(s, 130, 55, value, ttgo_text_width(value, true) < 103, WHITE);
    if (v->reading.online && !v->reading.gap_reset) {
        snprintf(value, sizeof(value), "Quality %u/100", v->reading.quality);
        label(s, 9, 88, value, false, CYAN);
        snprintf(value, sizeof(value), "%u Hz   CH %u", (unsigned)(v->reading.rate_hz + 0.5f),
                 v->channel);
        label(s, 130, 88, value, false, CYAN);
    } else label(s, 9, 88, "No CSI", false, AMBER);
    footer(s, v);
}

void ttgo_render(const ttgo_view_t *v, unsigned y, uint16_t *pixels)
{
    strip_t s = {(int)y, pixels};
    rect(s, 0, s.y, TTGO_WIDTH, TTGO_ROWS, BG);
    bool homekit = v->setup == TTGO_STA && v->ip[0] && v->homekit[0];
    header(s, v, homekit);
    if (homekit) {
        homekit_screen(s, v->homekit);
        return;
    }
    switch (v->page) {
    case TTGO_HEAT: heatmap(s, v); break;
    case TTGO_STATS: statistics(s, v); break;
    default: live(s, v); break;
    }
}
