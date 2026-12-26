#include "radar_ttgo.h"
#include "portal.h"
#include "radar.h"
#include "radar_target.h"
#include "ttgo_panel.h"
#ifdef RADAR_HOMEKIT
#include "radar_homekit.h"
#endif

#include <stdlib.h>
#include <string.h>

#include "driver/gpio.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

enum { PAGE_BUTTON = 35 };
static const char *TAG = "ttgo";

typedef struct {
    bool raw, down;
    uint32_t changed, pressed;
} button_t;

// Only act on a debounced release. Holding BOOT for Wi-Fi setup must never
// also start a calibration when the user lets go.
static bool tap(button_t *button, unsigned pin, uint32_t now)
{
    bool down = !gpio_get_level(pin);
    if (down != button->raw) {
        button->raw = down;
        button->changed = now;
    }
    if (down == button->down || now - button->changed < 30) return false;
    button->down = down;
    if (down) button->pressed = now;
    return !down && now - button->pressed < 1000;
}

static bool snapshot(ttgo_view_t *view)
{
    portal_status_t portal;
    bool known = portal_try_status(&portal);
    if (known) {
        ttgo_setup_t setup = TTGO_STA;
        if (portal.active && strcmp(portal.state, "connected")) {
            setup = !strcmp(portal.state, "failed") ? TTGO_FAILED :
                    !strcmp(portal.state, "connecting") ? TTGO_JOIN : TTGO_AP;
        }
#ifndef RADAR_HOMEKIT
        if (setup != view->setup) view->page = TTGO_LIVE;
#endif
        view->setup = setup;
        memcpy(view->hotspot, portal.ssid, sizeof(view->hotspot));
    }
#ifdef RADAR_HOMEKIT
    _Static_assert(TTGO_LIVE == 0 && TTGO_HEAT == 1 && TTGO_STATS == 2, "Home display page order");
    view->page = radar_homekit_page();
#endif
    radar_ttgo_snapshot(view);
    bool station = known && !portal.active && view->ip[0];
#ifdef RADAR_HOMEKIT
    if (!station || !radar_homekit_screen(view->homekit))
        memset(view->homekit, 0, sizeof(view->homekit));
#endif
    return station;
}

static void display_task(void *arg)
{
    ttgo_view_t *view = calloc(1, sizeof(*view));
    uint16_t *pixels = malloc(TTGO_WIDTH * TTGO_ROWS * sizeof(*pixels));
    // GPIO35 is input-only with an external pull-up. The portal owns GPIO0.
    const gpio_config_t input = {
        .pin_bit_mask = 1ULL << PAGE_BUTTON, .mode = GPIO_MODE_INPUT
    };
    esp_err_t err = view && pixels ? gpio_config(&input) : ESP_ERR_NO_MEM;
    if (err == ESP_OK) err = ttgo_panel_init();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Display unavailable: %s", esp_err_to_name(err));
        free(view);
        free(pixels);
        vTaskDelete(NULL);
        return;
    }
    button_t page = {0}, boot = {0};
#ifdef RADAR_HOMEKIT
    bool shown = false, dark = false;
#endif
    int64_t refresh_at = 0;
    bool ready = false;
    for (;;) {
        int64_t now = esp_timer_get_time() / 1000;
        bool next_page = tap(&page, PAGE_BUTTON, now);
        bool calibrate = tap(&boot, RADAR_BOOT_PIN, now);
#ifdef RADAR_HOMEKIT
        // Consume a short wake gesture without changing pages or recalibrating.
        if (dark && (next_page || calibrate)) {
            radar_homekit_wake();
            refresh_at = 0;
            next_page = calibrate = false;
        }
        if (view->setup != TTGO_STA || !view->ip[0]) next_page = calibrate = false;
        // A two-second hold cannot also qualify as a tap on release.
        if (!page.down) shown = false;
        if (!shown && page.down && page.raw && (uint32_t)now - page.pressed >= 2000) {
            shown = true;
            if (snapshot(view)) radar_homekit_show();
            refresh_at = 0;
        }
#endif
        if (next_page && !view->homekit[0]) {
            view->page = (view->page + 1) % TTGO_PAGES;
#ifdef RADAR_HOMEKIT
            radar_homekit_set(HOME_PAGE, view->page);
#endif
            ESP_LOGI(TAG, "Page %u", (unsigned)view->page + 1);
            refresh_at = 0;
        }
        if (calibrate && !view->homekit[0]) {
            view->page = TTGO_LIVE;
#ifdef RADAR_HOMEKIT
            radar_homekit_set(HOME_PAGE, TTGO_LIVE);
#endif
            snapshot(view);
            if (view->ip[0] && view->setup == TTGO_STA) {
                radar_calibrate();
                ESP_LOGI(TAG, "Calibration requested");
            }
            refresh_at = 0;
        }
        if (now >= refresh_at) {
            ttgo_setup_t previous = view->setup;
            snapshot(view);
#ifdef RADAR_HOMEKIT
            bool connecting = view->setup != TTGO_STA || !view->ip[0];
            if (!connecting && !view->homekit[0] && !radar_homekit_display_on()) {
                err = ttgo_panel_blank();
                dark = err == ESP_OK;
                if (!dark) ESP_LOGW(TAG, "Backlight off failed: %s", esp_err_to_name(err));
                refresh_at = now + (dark ? 250 : 3000);
                continue;
            }
#endif
            // The hotspot name and setup address are fixed. Leave a static
            // screen in panel RAM until a state change or button press.
            if (ready && refresh_at && view->page == TTGO_LIVE &&
                view->setup != TTGO_STA && view->setup == previous) {
                refresh_at = now + 250;
                continue;
            }
#ifdef RADAR_HOMEKIT
            // Connection screens override the selected page only while needed.
            ttgo_page_t selected = view->page;
            if (connecting || view->calibrating) view->page = TTGO_LIVE;
#endif
            for (int y = 0; y < TTGO_HEIGHT; y += TTGO_ROWS) {
                ttgo_render(view, y, pixels);
                err = ttgo_panel_draw(y, TTGO_ROWS, pixels);
                if (err != ESP_OK) break;
            }
#ifdef RADAR_HOMEKIT
            view->page = selected;
            if (err == ESP_OK) dark = false;
#endif
            if (err != ESP_OK) ESP_LOGW(TAG, "Display write failed: %s", esp_err_to_name(err));
            else if (!ready) ESP_LOGI(TAG, "ST7789 240x135 ready, buttons GPIO0/35");
            ready = err == ESP_OK;
            refresh_at = now + (ready ? 250 : 3000);
        }
        vTaskDelay(pdMS_TO_TICKS(20));
    }
}

void radar_ttgo_start(void)
{
    if (xTaskCreatePinnedToCore(display_task, "radar_tft", 4096, NULL, 2, NULL,
                                CONFIG_FREERTOS_NUMBER_OF_CORES - 1) != pdPASS)
        ESP_LOGE(TAG, "Could not start display task");
}
