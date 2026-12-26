#include "home_settings.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static void check_setup_code(void)
{
    char hap[11], display[10];
    home_format_setup_code(87160324u, hap, display);
    assert(!strcmp(hap, "871-60-324") && !strcmp(display, "8716-0324"));
    home_format_setup_code(90001u, hap, display);
    assert(!strcmp(hap, "000-90-001") && !strcmp(display, "0009-0001"));
    home_format_setup_code(4199999998u, hap, display);
    assert(!strcmp(hap, "999-99-998") && !strcmp(display, "9999-9998"));
}

static void check_migration(void)
{
    // Missing, unknown version, bad threshold, bad interval, invalid page.
    const uint32_t invalid[] = {
        0, 0x020a4b0f, 0x010a000f, 0x010a650f, 0x01044b0f, 0x01794b0f, 0x010a4b3f
    };
    for (unsigned i = 0; i < sizeof invalid / sizeof invalid[0]; ++i) {
        for (unsigned legacy = 0; legacy < 4; ++legacy) {
            home_settings_t cfg = home_settings_load(true, legacy, invalid[i]);
            assert(cfg.display == !!(legacy & 1) && cfg.filter == !!(legacy & 2));
            assert(cfg.alerts && !cfg.rotate && cfg.page == 0 && cfg.fixed_page == 0);
            assert(cfg.strong_threshold == 75 && cfg.rotate_seconds == 10);
            assert(home_settings_pack(&cfg) == (0x010a4b04u | legacy));
        }
    }
}

static void reject(home_settings_t *cfg, home_control_id_t control, int value)
{
    uint32_t saved = home_settings_pack(cfg);
    int page = cfg->page;
    uint64_t deadline = cfg->next_page_ms;
    assert(!home_settings_set(cfg, control, value, 100));
    assert(saved == home_settings_pack(cfg) && cfg->page == page && cfg->next_page_ms == deadline);
}

static void check_bounds(void)
{
    home_settings_t cfg = home_settings_load(true, 1, 0);
    const home_control_id_t switches[] = {HOME_DISPLAY, HOME_FILTER, HOME_ALERTS, HOME_ROTATE};
    for (unsigned i = 0; i < sizeof switches / sizeof switches[0]; ++i) {
        reject(&cfg, switches[i], -1);
        reject(&cfg, switches[i], 2);
    }
    reject(&cfg, HOME_CALIBRATE, 1); // Momentary action, never persisted.
    reject(&cfg, HOME_PAGE, -1);
    reject(&cfg, HOME_PAGE, 3);
    reject(&cfg, HOME_THRESHOLD, 0);
    reject(&cfg, HOME_THRESHOLD, 101);
    reject(&cfg, HOME_INTERVAL, 4);
    reject(&cfg, HOME_INTERVAL, 121);
    for (int high = 0; high <= 1; ++high) {
        int threshold = high ? 100 : 1, interval = high ? 120 : 5;
        assert(home_settings_set(&cfg, HOME_THRESHOLD, threshold, 0));
        assert(home_settings_set(&cfg, HOME_INTERVAL, interval, 0));
        cfg = home_settings_load(true, 0, home_settings_pack(&cfg));
        assert(cfg.strong_threshold == threshold && cfg.rotate_seconds == interval);
    }
}

static void check_c3(void)
{
    home_settings_t cfg = home_settings_load(false, 0, 0x010a4b2f); // TTGO, rotating from page 2.
    assert(cfg.page == -1 && cfg.fixed_page == -1 && !cfg.rotate);
    reject(&cfg, HOME_PAGE, 1);
    reject(&cfg, HOME_ROTATE, 1);
    reject(&cfg, HOME_INTERVAL, 10);
    assert(home_settings_set(&cfg, HOME_DISPLAY, 0, 0));
    assert(home_settings_set(&cfg, HOME_FILTER, 0, 0));
    assert(home_settings_set(&cfg, HOME_ALERTS, 0, 0));
    assert(home_settings_set(&cfg, HOME_THRESHOLD, 90, 0));
    cfg = home_settings_load(false, 3, home_settings_pack(&cfg));
    assert(!cfg.display && !cfg.filter && !cfg.alerts && cfg.strong_threshold == 90);
    assert(cfg.page == -1 && !cfg.rotate);
}

static void check_rotation(void)
{
    home_settings_t cfg = home_settings_load(true, 0, 0);
    uint64_t start = UINT32_MAX - 1000u;
    assert(home_settings_set(&cfg, HOME_ROTATE, 1, start));
    assert(cfg.display && cfg.rotate);
    assert(home_settings_set(&cfg, HOME_INTERVAL, 5, start + 500));
    uint32_t saved = home_settings_pack(&cfg);
    home_settings_tick(&cfg, true, start + 5499);
    assert(cfg.page == 0);
    home_settings_tick(&cfg, true, start + 5500);
    assert(cfg.page == 1 && home_settings_pack(&cfg) == saved);
    assert(home_settings_set(&cfg, HOME_ROTATE, 0, start + 5600));
    cfg = home_settings_load(true, 0, home_settings_pack(&cfg));
    assert(!cfg.rotate && cfg.page == 1 && cfg.fixed_page == 1);

    assert(home_settings_set(&cfg, HOME_ROTATE, 1, 0));
    assert(home_settings_set(&cfg, HOME_DISPLAY, 0, 100));
    assert(home_settings_set(&cfg, HOME_PAGE, 2, 200));
    assert(cfg.display && !cfg.rotate && cfg.page == 2 && cfg.fixed_page == 2);
    home_settings_tick(&cfg, true, 6000);
    assert(cfg.page == 2);
    assert(home_settings_set(&cfg, HOME_ROTATE, 1, 6000));
    cfg = home_settings_load(true, 0, home_settings_pack(&cfg));
    assert(cfg.rotate && cfg.page == 2 && cfg.next_page_ms == 0);
    home_settings_tick(&cfg, true, 100);
    assert(cfg.page == 2);
    home_settings_tick(&cfg, true, 5100);
    assert(cfg.page == 0 && cfg.fixed_page == 2);
}

static void check_pause(void)
{
    for (int blank = 0; blank <= 1; ++blank) {
        home_settings_t cfg = home_settings_load(true, 1, 0);
        assert(home_settings_set(&cfg, HOME_ROTATE, 1, 0));
        if (blank) assert(home_settings_set(&cfg, HOME_DISPLAY, 0, 500));
        home_settings_tick(&cfg, blank, 20000); // Either display off or unavailable.
        assert(cfg.rotate && cfg.page == 0 && cfg.next_page_ms == 0);
        if (blank) assert(home_settings_set(&cfg, HOME_DISPLAY, 1, 21000));
        home_settings_tick(&cfg, true, 21000);
        home_settings_tick(&cfg, true, 30999);
        assert(cfg.page == 0);
        home_settings_tick(&cfg, true, 31000);
        assert(cfg.page == 1);
    }
}

int main(void)
{
    check_setup_code();
    check_migration();
    check_bounds();
    check_c3();
    check_rotation();
    check_pause();
    puts("Home settings migration, bounds, C3, persistence, page rotation and pause checks passed.");
    return 0;
}
