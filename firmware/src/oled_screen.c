#include "oled_screen.h"

#include <stdio.h>
#include <string.h>

// Column glyphs. Narrow digits and dots fit even a 15-character IPv4 address.
static const uint8_t font['t' + 1][5] = {
    ['%'] = {0x43,0x23,0x08,0x64,0x62}, ['-'] = {8,8,8,8}, ['.'] = {0x60},
    ['0'] = {0x3e,0x41,0x41,0x3e}, ['1'] = {0x42,0x7f,0x40},
    ['2'] = {0x62,0x51,0x49,0x46}, ['3'] = {0x22,0x41,0x49,0x36},
    ['4'] = {0x18,0x14,0x12,0x7f}, ['5'] = {0x27,0x45,0x45,0x39},
    ['6'] = {0x3e,0x49,0x49,0x32}, ['7'] = {0x01,0x71,0x0d,0x03},
    ['8'] = {0x36,0x49,0x49,0x36}, ['9'] = {0x26,0x49,0x49,0x3e},
    ['A'] = {0x7e,9,9,9,0x7e}, ['B'] = {0x7f,0x49,0x49,0x49,0x36},
    ['C'] = {0x3e,0x41,0x41,0x41,0x22}, ['D'] = {0x7f,0x41,0x41,0x22,0x1c},
    ['E'] = {0x7f,0x49,0x49,0x49,0x41}, ['F'] = {0x7f,9,9,9,1},
    ['H'] = {0x7f,8,8,8,0x7f}, ['I'] = {0x41,0x7f,0x41},
    ['J'] = {0x20,0x40,0x41,0x3f,1}, ['K'] = {0x7f,8,0x14,0x22,0x41},
    ['L'] = {0x7f,0x40,0x40,0x40}, ['M'] = {0x7f,2,0x0c,2,0x7f},
    ['N'] = {0x7f,4,8,0x10,0x7f}, ['O'] = {0x3e,0x41,0x41,0x41,0x3e},
    ['P'] = {0x7f,9,9,9,6},
    ['R'] = {0x7f,9,0x19,0x29,0x46}, ['S'] = {0x26,0x49,0x49,0x49,0x32},
    ['T'] = {1,1,0x7f,1,1}, ['U'] = {0x3f,0x40,0x40,0x40,0x3f},
    ['W'] = {0x3f,0x40,0x38,0x40,0x3f}, ['Z'] = {0x61,0x51,0x49,0x45,0x43},
    ['a'] = {0x20,0x54,0x54,0x54,0x78}, ['d'] = {0x38,0x44,0x44,0x7f},
    ['f'] = {4,0x7e,5,1}, ['i'] = {0x44,0x7d,0x40}, ['l'] = {0x41,0x7f,0x40},
    ['o'] = {0x38,0x44,0x44,0x38}, ['r'] = {0x7c,8,4,4},
    ['s'] = {0x48,0x54,0x54,0x24}, ['t'] = {4,0x3f,0x44,0x20}
};

static void pixel(oled_frame_t *f, unsigned x, unsigned y)
{
    if (x < OLED_WIDTH && y < OLED_PAGES * 8)
        f->page[y / 8][x] |= 1u << (y % 8);
}

static unsigned width(unsigned char ch)
{
    if (ch > 't' || ch == ' ') return 3;
    unsigned n = 5;
    while (n > 1 && !font[ch][n - 1]) --n;
    return n;
}

static void text(oled_frame_t *f, int x, unsigned y, const char *s, unsigned sx, unsigned sy)
{
    if (x < 0) {
        unsigned length = 0;
        for (const char *p = s; *p; ++p) length += width(*p) + 1;
        x = (OLED_WIDTH - (int)(length * sx) + (int)sx) / 2;
    }
    for (; *s; ++s) {
        unsigned char ch = *s;
        unsigned w = width(ch);
        const uint8_t *glyph = font[ch <= 't' ? ch : ' '];
        for (unsigned col = 0; col < w * sx; ++col)
            for (unsigned row = 0; row < 7 * sy; ++row)
                if (glyph[col / sx] & (1u << (row / sy))) pixel(f, x + col, y + row);
        x += (w + 1) * sx;
    }
}

static void meter(oled_frame_t *f, unsigned value, unsigned threshold)
{
    unsigned fill = (value * 66 + 50) / 100;
    unsigned marker = threshold ? 3 + (threshold * 66 + 50) / 100 : 0;
    for (unsigned x = 1; x <= 70; ++x) {
        pixel(f, x, 26);
        pixel(f, x, 30);
        // Invert the marker inside the bar so it remains visible above threshold.
        bool filled = x >= 3 && x < 3 + fill;
        if (x == 1 || x == 70 || filled != (x == marker))
            for (unsigned y = 27; y < 30; ++y) pixel(f, x, y);
    }
    if (marker) {
        pixel(f, marker, 25);
        pixel(f, marker, 31);
    }
}

void oled_render(oled_frame_t *f, const oled_view_t *v,
                 const char *hotspot, const char *setup_state)
{
    memset(f, 0, sizeof(*f));
    if (hotspot && (strcmp(setup_state, "connected") || !v->ip[0])) {
        const char *title = !strcmp(setup_state, "connecting") ? "WIFI..." :
                            !strcmp(setup_state, "failed") ? "BRAK WIFI" : "USTAW WIFI";
        text(f, -1, 0, title, 1, 1);
        // Split the setup SSID at its space, keeping the board-specific suffix.
        const char *suffix = strchr(hotspot, ' ');
        text(f, -1, 11, "Lolisoft", 1, 1);
        text(f, -1, 20, suffix ? suffix + 1 : hotspot, 1, 1);
        text(f, -1, 32, "192.168.4.1", 1, 1);
        return;
    }
    if (!v->ip[0]) {
        text(f, -1, 1, "WIFI...", 2, 2);
        text(f, -1, 21, "USTAW WIFI", 1, 1);
        text(f, -1, 32, "BOOT 4 S", 1, 1);
        return;
    }

    if (!hotspot && v->homekit[0]) {
        const char *message = v->homekit;
        if (!strcmp(message, "Paired")) message = "SPAROWANO";
        else if (!strcmp(message, "Starting")) message = "START...";
        else if (!strcmp(message, "Identify")) message = "TO JA";
        text(f, -1, 0, "APPLE HOME", 1, 1);
        text(f, -1, 13, message, 1, 2);
        bool code = message[0] >= '0' && message[0] <= '9';
        text(f, -1, 33, code ? "KOD HOMEKIT" : "WIFI RADAR", 1, 1);
        return;
    }

    text(f, -1, 33, v->ip, 1, 1);
    const detector_reading_t *r = &v->reading;
    if (r->gap_reset || (!r->online && !v->calibrating)) {
        text(f, -1, 1, "BRAK CSI", 1, 2);
        text(f, -1, 20, "WIFI OK", 1, 1);
        return;
    }
    char label[16];
    if (!r->calibrated) {
        text(f, -1, 0, "KALIBRACJA", 1, 2);
        snprintf(label, sizeof(label), "%u%%", r->progress);
        meter(f, r->progress, 0);
    } else {
        text(f, -1, 0, r->motion ? "RUCH" : r->changed ? "ZMIANA" : "CISZA", 2, 2);
        snprintf(label, sizeof(label), "AKT %u", r->activity);
        meter(f, r->activity, r->threshold);
    }
    text(f, 1, 17, label, 1, 1);
    // Signal bars and RSSI in dBm. Reserve room for a three-digit magnitude.
    for (unsigned i = 0; i < 4; ++i) {
        unsigned height = v->rssi >= -90 + 10 * (int)i ? 1 + 2 * i : 1;
        for (unsigned h = 0; h < height; ++h)
            for (unsigned w = 0; w < 2; ++w) pixel(f, 39 + i * 3 + w, 23 - h);
    }
    snprintf(label, sizeof(label), "%d", v->rssi);
    text(f, 52, 17, label, 1, 1);
}
