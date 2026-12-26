#include "radar_oled.h"
#include "portal.h"
#include "sensor_drivers.h"
#ifdef RADAR_HOMEKIT
#include "radar_homekit.h"
#include "radar_target.h"
#include "driver/gpio.h"
#include "esp_timer.h"
#endif

#include <string.h>

#include "esp_log.h"

// Super Mini 0.42" panel. Its flex cable uses GPIO5/6, independent of
// the default I2C pin labels on the expansion headers.
static const sensor_config_t panel = {.enabled = 1, .pin = 5, .scl = 6, .address = 0x3c};
// This Super Mini exposes the central 72 columns and starts at COM12.
// For the unshifted SSD1306 ER panel use column 28 and COM0 instead.
enum { PANEL_COLUMN = 30, PANEL_COM = 12 };
static i2c_master_dev_handle_t device;
static oled_frame_t previous;
static bool ready, dark;

const sensor_config_t *radar_oled_init(const sensor_config_t slots[SENSOR_SLOTS])
{
    if (sensor_conflict(slots, &panel)) {
        ESP_LOGI("oled", "Skipping OLED probe to preserve configured GPIO or I2C bus");
        return NULL;
    }
    esp_err_t err = sensor_i2c_attach(&panel, &device, true);
    if (err != ESP_OK) {
        ESP_LOGI("oled", "No OLED at 0x3C on GPIO5/6 (%s)", esp_err_to_name(err));
        return NULL;
    }
    ESP_LOGI("oled", "Detected device at 0x3C on GPIO5/6");
    return &panel;
}

static bool send_bytes(const uint8_t *bytes, size_t count)
{
    return i2c_master_transmit(device, bytes, count, 30) == ESP_OK;
}

static bool draw(const oled_frame_t *frame)
{
    // Native 40-row multiplex and page addressing.
    // Keep the glass dark until all five pages have been written.
    static const uint8_t init[] = {
        0x00, 0xae, 0x2e, 0xd5, 0x80, 0xa8, 39, 0xd3, PANEL_COM, 0x40,
        0xad, 0x30, 0x8d, 0x14, 0x20, 0x02, 0xa1, 0xc8, 0xda, 0x12,
        0x81, 0x80, 0xd9, 0x22, 0xdb, 0x20, 0xa4, 0xa6
    };
    static const uint8_t on[] = {0x00, 0xaf};
    if (!ready && !send_bytes(init, sizeof(init))) return false;
    for (unsigned p = 0; p < OLED_PAGES; ++p) {
        if (ready && !dark && !memcmp(frame->page[p], previous.page[p], OLED_WIDTH)) continue;
        const uint8_t pos[] = {0x00, 0xb0 | p, PANEL_COLUMN & 15, 0x10 | (PANEL_COLUMN >> 4)};
        uint8_t data[1 + OLED_WIDTH] = {0x40};
        memcpy(data + 1, frame->page[p], OLED_WIDTH);
        if (!send_bytes(pos, sizeof(pos)) || !send_bytes(data, sizeof(data))) return false;
    }
    // On wake replace every page, including any old pairing code, before DISPLAY ON.
    return (ready && !dark) || send_bytes(on, sizeof(on));
}

#ifdef RADAR_HOMEKIT
// Sample the shared BOOT input without taking over the portal's four-second hold.
static bool boot_tapped(uint32_t now)
{
    static bool raw, down;
    static uint32_t changed, pressed;
    bool level = !gpio_get_level(RADAR_BOOT_PIN);
    if (level != raw) {
        raw = level;
        changed = now;
    }
    if (raw == down || now - changed < 30) return false;
    down = raw;
    if (down) pressed = now;
    return !down && now - pressed < 1000;
}
#endif

unsigned radar_oled_refresh(void)
{
#ifdef RADAR_HOMEKIT
    // Let the sensor worker poll the button between regular 4 Hz display updates.
    static int64_t next_frame;
    int64_t now = esp_timer_get_time() / 1000;
    bool tapped = boot_tapped(now);
    if (tapped && dark) radar_homekit_wake();
    if (!tapped && now < next_frame) return 20;
    next_frame = now + 250;
#endif
    portal_status_t setup;
    if (!portal_try_status(&setup)) return 250;
    oled_view_t view = {0};
    radar_oled_snapshot(&view);
#ifdef RADAR_HOMEKIT
    if (view.ip[0] && !setup.active) {
        if (tapped) radar_homekit_show();
        if (!radar_homekit_screen(view.homekit) && !radar_homekit_display_on()) {
            if (!dark) {
                static const uint8_t off[] = {0x00, 0xae};
                if (!send_bytes(off, sizeof(off))) {
                    ESP_LOGW("oled", "Display off failed, retrying");
                    return 250;
                }
                dark = true;
                memset(&previous, 0, sizeof(previous));
            }
            return 20;
        }
    }
#endif
    oled_frame_t frame;
    oled_render(&frame, &view, setup.active ? setup.ssid : NULL, setup.state);
    if (!draw(&frame)) {
        ESP_LOGW("oled", "Display write failed, retrying in 5 s");
        ready = false;
        return 5000;
    }
    if (!ready) ESP_LOGI("oled", "72x40 display initialized");
    previous = frame;
    ready = true;
    dark = false;
#ifdef RADAR_HOMEKIT
    return 20;
#else
    return 250;
#endif
}
