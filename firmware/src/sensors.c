#include "sensors.h"
#include "sensor_drivers.h"
#include "radar_target.h"
#if CONFIG_RADAR_C3_OLED
#include "radar_oled.h"
#endif

#include <inttypes.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "nvs.h"

typedef struct {
    uint64_t at;
    float values[3];
    bool ok;
} reading_t;

// The worker owns all hardware, including interrupt allocation and release.
// The HTTP task is the sole command producer. It waits for acknowledgment
// before returning to the client or reading the modified slot configuration.
static const sensor_board_t *board;
static const sensor_config_t *oled;
static sensor_config_t slots[SENSOR_SLOTS];
static reading_t readings[SENSOR_SLOTS];
static portMUX_TYPE guard = portMUX_INITIALIZER_UNLOCKED;
static uint64_t due[SENSOR_SLOTS], started[SENSOR_SLOTS];
static SemaphoreHandle_t request, done;
static struct {
    unsigned slot;
    bool write, on;
    sensor_config_t cfg;
    esp_err_t result;
} command;

static uint64_t now_ms(void)
{
    return esp_timer_get_time() / 1000;
}

static bool load_settings(void)
{
    nvs_handle_t config;
    if (nvs_open("radar", NVS_READONLY, &config) != ESP_OK) return false;
    size_t bytes = sizeof(slots);
    esp_err_t err = nvs_get_blob(config, "sensors_v1", slots, &bytes);
    nvs_close(config);
    if (err != ESP_OK || bytes != sizeof(slots)) return false;
    for (unsigned i = 0; i < SENSOR_SLOTS; ++i) {
        if (!slots[i].type && !slots[i].enabled) continue;
        if (!sensor_config_valid(board, &slots[i])) return false;
    }
    return !sensor_conflict(slots, NULL);
}

static esp_err_t save_settings(const sensor_config_t *updated)
{
    nvs_handle_t config;
    esp_err_t err = nvs_open("radar", NVS_READWRITE, &config);
    if (err == ESP_OK) {
        err = nvs_set_blob(config, "sensors_v1", updated, sizeof(slots));
        if (err == ESP_OK) err = nvs_commit(config);
        nvs_close(config);
    }
    return err;
}

static void publish(unsigned i, reading_t r)
{
    portENTER_CRITICAL(&guard);
    readings[i] = r;
    portEXIT_CRITICAL(&guard);
}

static esp_err_t set_output(unsigned i, bool on)
{
    esp_err_t err = sensor_driver_write(i, &slots[i], on);
    uint64_t now = now_ms();
    publish(i, (reading_t){.at = now, .ok = err == ESP_OK, .values = {on}});
    due[i] = now + slots[i].interval * 1000;
    return err;
}

static void apply_command(void)
{
    unsigned i = command.slot;
    if (command.write) {
        command.result = set_output(i, command.on);
        return;
    }
    sensor_driver_release(i);
    slots[i] = command.cfg;
    due[i] = started[i] = 0;
    publish(i, (reading_t){0});
    if (slots[i].enabled && slots[i].type == SENSOR_OUTPUT) set_output(i, false);
    command.result = ESP_OK;
}

static void sample(unsigned i, uint64_t now)
{
    const sensor_config_t *cfg = &slots[i];
    if (cfg->type == SENSOR_OUTPUT) {
        // Report the requested level, not electrical feedback. On boot or
        // after a failed write only ever try to initialize the pin to off.
        reading_t r = readings[i];
        if (!r.ok) {
            set_output(i, false);
            return;
        }
        r.at = now;
        publish(i, r);
        due[i] = now + cfg->interval * 1000;
        return;
    }
    if (!started[i]) started[i] = now;
    reading_t r = {0};
    esp_err_t err = sensor_driver_read(i, cfg, r.values);
    if (err == ESP_ERR_NOT_FINISHED) {
        due[i] = now_ms() + 50;
        return;
    }
    r.at = now_ms();
    r.ok = err == ESP_OK;
    for (unsigned j = 0; j < sensor_channels(cfg->type); ++j)
        if (!isfinite(r.values[j])) r.ok = false;
    publish(i, r);
    due[i] = started[i] + cfg->interval * 1000;
    started[i] = 0;
}

static void sensor_worker(void *arg)
{
#if CONFIG_RADAR_C3_OLED
    oled = radar_oled_init(slots);
    uint64_t refresh_at = 0;
    xSemaphoreGive(done);
#endif
    for (;;) {
        uint64_t next = UINT64_MAX;
        for (unsigned i = 0; i < SENSOR_SLOTS; ++i) {
            if (!slots[i].enabled) continue;
            uint64_t now = now_ms();
            if (due[i] <= now) sample(i, now);
            if (due[i] < next) next = due[i];
        }
#if CONFIG_RADAR_C3_OLED
        if (oled) {
            uint64_t now = now_ms();
            if (refresh_at <= now) refresh_at = now + radar_oled_refresh();
            if (refresh_at < next) next = refresh_at;
        }
#endif
        uint64_t now = now_ms();
        TickType_t wait = next == UINT64_MAX ? portMAX_DELAY :
                          next <= now ? 0 : pdMS_TO_TICKS(next - now) + 1;
        if (xSemaphoreTake(request, wait) == pdTRUE) {
            apply_command();
            xSemaphoreGive(done);
        }
    }
}

void sensors_init(void)
{
    board = sensor_board(RADAR_BOARD);
    if (!load_settings()) memset(slots, 0, sizeof(slots));
#if CONFIG_RADAR_TTGO_DISPLAY
    // Validate saved ESP32 records first, then keep conflicting slots editable
    // but inactive. Never drive these pins, even to initialize an output to off.
    board = &sensor_board_ttgo;
    unsigned disabled = sensor_disable_unavailable(board, slots);
    for (unsigned i = 0; i < SENSOR_SLOTS; ++i) {
        if (disabled & (1u << i))
            ESP_LOGW("sensors", "Slot %u disabled, GPIO unavailable on TTGO T-Display", i + 1);
    }
#endif
    request = xSemaphoreCreateBinary();
    done = xSemaphoreCreateBinary();
    if (!request || !done ||
        xTaskCreatePinnedToCore(sensor_worker, "radar_modules", 4608, NULL, 2, NULL,
                                CONFIG_FREERTOS_NUMBER_OF_CORES - 1) != pdPASS) {
        if (request) vSemaphoreDelete(request);
        if (done) vSemaphoreDelete(done);
        request = done = NULL;
        ESP_LOGE("sensors", "Could not start sensor worker");
        return;
    }
#if CONFIG_RADAR_C3_OLED
    // Publish the fixed pin assignment before starting the HTTP server.
    xSemaphoreTake(done, portMAX_DELAY);
#endif
}

static esp_err_t submit(unsigned slot, bool write, bool on)
{
    command.slot = slot;
    command.write = write;
    command.on = on;
    xSemaphoreGive(request);
    xSemaphoreTake(done, portMAX_DELAY);
    return command.result;
}

esp_err_t sensors_set(unsigned slot, const sensor_config_t *cfg, const char **error)
{
    if (!request) return ESP_FAIL;
    if (slot >= SENSOR_SLOTS || (cfg && !sensor_config_valid(board, cfg))) {
        *error = "Check the name, GPIO, address and sampling interval";
        return ESP_ERR_INVALID_ARG;
    }
    if (!cfg && !slots[slot].type) {
        *error = "Module no longer exists";
        return ESP_ERR_INVALID_STATE;
    }
    sensor_config_t updated[SENSOR_SLOTS];
    memcpy(updated, slots, sizeof(slots));
    updated[slot] = cfg ? *cfg : (sensor_config_t){0};
    *error = sensor_conflict(updated, oled);
    if (*error) return ESP_ERR_INVALID_STATE;
    if (memcmp(slots, updated, sizeof(slots)) && save_settings(updated) != ESP_OK) {
        *error = "Could not save sensor settings";
        return ESP_FAIL;
    }
    command.cfg = updated[slot];
    return submit(slot, false, false);
}

esp_err_t sensors_write(unsigned slot, bool on, const char **error)
{
    if (!request) return ESP_FAIL;
    if (slot >= SENSOR_SLOTS || slots[slot].type != SENSOR_OUTPUT || !slots[slot].enabled) {
        *error = "Choose an enabled output";
        return ESP_ERR_INVALID_STATE;
    }
    if (submit(slot, true, on) != ESP_OK) {
        *error = "GPIO write failed";
        return ESP_FAIL;
    }
    return ESP_OK;
}

size_t sensors_json(char *buf, size_t capacity, uint32_t session)
{
    if (!request || !board) return 0;
    reading_t view[SENSOR_SLOTS];
    portENTER_CRITICAL(&guard);
    memcpy(view, readings, sizeof(view));
    portEXIT_CRITICAL(&guard);
    size_t written = 0;
#define ADD(...) do { \
    int n = snprintf(buf + written, capacity - written, __VA_ARGS__); \
    if (n < 0 || (size_t)n >= capacity - written) return 0; \
    written += (size_t)n; \
} while (0)
    ADD("{\"session\":%" PRIu32 ",\"uptime\":%" PRIu64 ",\"board\":\"%s\"",
        session, now_ms(), board->board);
    for (unsigned adc = 0; adc < 2; ++adc) {
        ADD(",\"%s\":[", adc ? "adc" : "pins");
        uint64_t mask = adc ? board->adc : board->pins;
        bool first = true;
        for (unsigned pin = 0; mask; ++pin, mask >>= 1) {
            if (!(mask & 1)) continue;
            ADD("%s%u", first ? "" : ",", pin);
            first = false;
        }
        ADD("]");
    }
    if (oled) ADD(",\"oled\":{\"pin\":%u,\"pin2\":%u,\"address\":%u}",
                  oled->pin, oled->scl, oled->address);
    ADD(",\"modules\":[");
    bool first = true;
    for (unsigned i = 0; i < SENSOR_SLOTS; ++i) {
        const sensor_config_t *c = &slots[i];
        if (!c->type) continue;
        const reading_t *r = &view[i];
        const char *state = !c->enabled ? "disabled" : !r->at ? "waiting" : r->ok ? "ok" : "error";
        // Names are validated ASCII on load and before every edit.
        ADD("%s{\"slot\":%u,\"type\":\"%s\",\"name\":\"%s\",\"pin\":%u,\"pin2\":%u,"
            "\"address\":%u,\"interval\":%u,\"enabled\":%s,\"invert\":%s,"
            "\"at\":%" PRIu64 ",\"state\":\"%s\",\"values\":[",
            first ? "" : ",", i + 1, sensor_names[c->type], c->name, c->pin, c->scl,
            c->address, c->interval, c->enabled ? "true" : "false", c->invert ? "true" : "false",
            r->at, state);
        if (r->ok) {
            for (unsigned j = 0; j < sensor_channels(c->type); ++j)
                ADD("%s%.2f", j ? "," : "", r->values[j]);
        }
        ADD("]}");
        first = false;
    }
    ADD("]}");
#undef ADD
    return written;
}
