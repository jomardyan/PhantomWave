#include "home_settings.h"

#include <stdio.h>

void home_format_setup_code(uint32_t number, char hap[11], char display[10])
{
    unsigned n = number % 100000000u;
    // Espressif HAP expects 3-2-3. Match the Home entry field on both screens.
    snprintf(hap, 11, "%03u-%02u-%03u", n / 100000, n / 1000 % 100, n % 1000);
    snprintf(display, 10, "%04u-%04u", n / 10000, n % 10000);
}

// Store all preferences in one NVS entry. Never write the automatically
// rotating page to flash. A missing entry preserves the two legacy switches.
home_settings_t home_settings_load(bool pages, uint8_t old_options, uint32_t saved)
{
    uint8_t flags = saved, threshold = saved >> 8, interval = saved >> 16;
    int page = (flags >> 4) & 3;
    if ((saved >> 24) != 1 || threshold < 1 || threshold > 100 ||
        interval < 5 || interval > 120 || page >= 3) {
        flags = (old_options & 3) | 4;
        threshold = 75;
        interval = 10;
        page = 0;
    }
    return (home_settings_t){
        .display = flags & 1, .filter = flags & 2, .alerts = flags & 4,
        .rotate = pages && (flags & 8), .page = pages ? page : -1,
        .fixed_page = pages ? page : -1, .strong_threshold = threshold,
        .rotate_seconds = interval
    };
}

uint32_t home_settings_pack(const home_settings_t *cfg)
{
    unsigned page = cfg->fixed_page >= 0 ? cfg->fixed_page : 0;
    return (1u << 24) | (cfg->rotate_seconds << 16) | (cfg->strong_threshold << 8) |
           (page << 4) | (cfg->rotate << 3) | (cfg->alerts << 2) |
           (cfg->filter << 1) | cfg->display;
}

bool home_settings_set(home_settings_t *cfg, home_control_id_t control, int value, uint64_t now_ms)
{
    if (control == HOME_THRESHOLD) {
        if (value < 1 || value > 100) return false;
        cfg->strong_threshold = value;
        return true;
    }
    if (control == HOME_PAGE || control == HOME_ROTATE || control == HOME_INTERVAL) {
        if (cfg->page < 0) return false;
        if (control == HOME_PAGE) {
            if (value < 0 || value > 2) return false;
            cfg->page = cfg->fixed_page = value;
            cfg->rotate = false;
            cfg->display = true;
        } else if (control == HOME_ROTATE) {
            if (value != 0 && value != 1) return false;
            cfg->rotate = value;
            if (value) cfg->display = true;
            else cfg->fixed_page = cfg->page;
        } else {
            if (value < 5 || value > 120) return false;
            cfg->rotate_seconds = value;
        }
        cfg->next_page_ms = now_ms + 1000u * cfg->rotate_seconds;
        return true;
    }
    if (value != 0 && value != 1) return false;
    switch (control) {
    case HOME_DISPLAY: cfg->display = value; break;
    case HOME_FILTER: cfg->filter = value; break;
    case HOME_ALERTS: cfg->alerts = value; break;
    default: return false;
    }
    return true;
}

void home_settings_tick(home_settings_t *cfg, bool available, uint64_t now_ms)
{
    if (!cfg->rotate || !cfg->display || !available) {
        cfg->next_page_ms = 0;
        return;
    }
    if (cfg->next_page_ms && now_ms < cfg->next_page_ms) return;
    if (cfg->next_page_ms) cfg->page = (cfg->page + 1) % 3;
    cfg->next_page_ms = now_ms + 1000u * cfg->rotate_seconds;
}
