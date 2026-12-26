#include "radar.h"
#include "provision.h"
#include "portal.h"
#include "radar_mqtt.h"
#ifdef RADAR_HOMEKIT
#include "radar_homekit.h"
#endif
#include "radar_led.h"
#if CONFIG_RADAR_C3_OLED
#include "radar_oled.h"
#elif CONFIG_RADAR_TTGO_DISPLAY
#include "radar_ttgo.h"
#endif
#include "sensors.h"
#include "csi_format.h"

#include <stdio.h>
#include <string.h>

#include "esp_event.h"
#include "esp_log.h"
#include "esp_random.h"
#include "esp_netif.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "mdns.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "ping/ping_sock.h"

static const char *TAG = "radar";
static QueueHandle_t samples;
static SemaphoreHandle_t model_lock;
static radar_status_t status;
static detector_t detector;
static esp_ping_handle_t probes;
static trace_point_t trace[RADAR_TRACE_SIZE];
static unsigned trace_next, trace_count;
static uint64_t next_point;
static pattern_t matcher;
static pattern_label_t prepare;
static uint64_t capture_at;
static const char *training_message;
static TaskHandle_t storage_task;
typedef struct {
    uint8_t router[6], channel, reserved;
    pattern_model_t model;
} saved_patterns_t;
// Only summary features are persisted. Samples stay in RAM. The pending copy
// stays immutable until the low priority flash writer releases status.saving.
static saved_patterns_t saved_patterns, pending_patterns;
typedef struct {
    uint32_t link;
    signatures_model_t model;
} saved_signatures_t;
static signatures_t sig;
static saved_signatures_t saved_sig, pending_sig;
static bool sig_saving, sig_error;
static uint64_t gesture_until;
static uint32_t gesture_serial;
static uint8_t gesture_slot;

typedef struct {
    int8_t iq[CSI_IQ_BYTES];
    int8_t rssi;
    bool invalid_word;
    uint32_t ms, generation;
} sample_t;

// The Wi-Fi callback never touches the detector or waits for a consumer.
static portMUX_TYPE radio_lock = portMUX_INITIALIZER_UNLOCKED;
static uint8_t bssid[6];
static bool linked;
static uint32_t radio_generation, model_generation, last_queued, queue_drops;
static uint64_t calibration_grace;

static uint64_t now_ms(void)
{
    return esp_timer_get_time() / 1000;
}

static void on_csi(void *ctx, wifi_csi_info_t *info)
{
    sample_t s;
    if (!info || !info->buf || info->rx_ctrl.rx_state != 0) return;
#if CONFIG_IDF_TARGET_ESP32C6
    if (info->rx_ctrl.cur_bb_format != RX_BB_FORMAT_HT ||
        !csi_ht20_valid(info->rx_ctrl.he_siga1, info->len)) return;
    const bool dc_centered = true;
#else
    if (info->len < sizeof(s.iq) || info->rx_ctrl.cwb) return;
    const bool dc_centered = false;
#endif
    s.ms = (uint32_t)now_ms();
    portENTER_CRITICAL(&radio_lock);
    bool accept = linked && s.ms - last_queued >= 20 &&
                  memcmp(info->mac, bssid, sizeof(bssid)) == 0;
    if (accept) last_queued = s.ms;
    s.generation = radio_generation;
    portEXIT_CRITICAL(&radio_lock);
    if (!accept) return;
    s.rssi = info->rx_ctrl.rssi;
    s.invalid_word = info->first_word_invalid;
    csi_copy_iq(s.iq, info->buf, dc_centered);
    if (xQueueSend(samples, &s, 0) != pdTRUE) {
        portENTER_CRITICAL(&radio_lock);
        queue_drops++;
        portEXIT_CRITICAL(&radio_lock);
    }
}

static void load_patterns(void)
{
    nvs_handle_t config;
    size_t size = sizeof(saved_patterns);
    if (nvs_open("radar", NVS_READONLY, &config) == ESP_OK) {
        size_t bytes = sizeof(saved_sig);
        if (nvs_get_blob(config, "signatures", &saved_sig, &bytes) != ESP_OK ||
            bytes != sizeof(saved_sig) || !signatures_model_valid(&saved_sig.model))
            memset(&saved_sig, 0, sizeof(saved_sig));
        if (nvs_get_blob(config, "examples", &saved_patterns, &size) != ESP_OK ||
            size != sizeof(saved_patterns) || !pattern_model_valid(&saved_patterns.model)) {
            memset(&saved_patterns, 0, sizeof(saved_patterns));
        }
        nvs_close(config);
    }
    pattern_init(&matcher, saved_patterns.channel ? &saved_patterns.model : NULL);
    signatures_init(&sig, saved_sig.link ? &saved_sig.model : NULL);
}

static void check_binding(void)
{
    status.signature_mismatch = saved_sig.link && status.link_id != saved_sig.link;
    status.mismatch = status.channel && saved_patterns.channel &&
        (saved_patterns.channel != status.channel || memcmp(saved_patterns.router, bssid, 6));
}

static void persist_task(void *arg)
{
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        // UI commands serialize model changes. Never hold model_lock during a flash write.
        xSemaphoreTake(model_lock, portMAX_DELAY);
        bool signature = sig_saving;
        xSemaphoreGive(model_lock);
        nvs_handle_t config;
        esp_err_t err = nvs_open("radar", NVS_READWRITE, &config);
        if (err == ESP_OK) {
            err = signature ? nvs_set_blob(config, "signatures", &pending_sig, sizeof(pending_sig)) :
                              nvs_set_blob(config, "examples", &pending_patterns, sizeof(pending_patterns));
            if (err == ESP_OK) err = nvs_commit(config);
            nvs_close(config);
        }
        xSemaphoreTake(model_lock, portMAX_DELAY);
        if (signature) {
            sig_error = err != ESP_OK;
            if (!sig_error) saved_sig = pending_sig;
            else signatures_init(&sig, saved_sig.link ? &saved_sig.model : NULL);
            sig_saving = false;
        } else if (err == ESP_OK) {
            saved_patterns = pending_patterns;
            training_message = saved_patterns.channel ? "accepted" : "cleared";
        } else {
            pattern_init(&matcher, saved_patterns.channel ? &saved_patterns.model : NULL);
            training_message = "save_error";
        }
        check_binding();
        status.saving = false;
        xSemaphoreGive(model_lock);
    }
}

static void save_sig(void)
{
    pending_sig.model = sig.model;
    pending_sig.link = 0;
    for (unsigned i = 0; i < SIGNATURE_SLOTS; ++i)
        if (sig.model.counts[i]) pending_sig.link = status.link_id;
    sig_saving = true;
    xTaskNotifyGive(storage_task);
}

static void persist_patterns(bool clear)
{
    pending_patterns = (saved_patterns_t){.model = matcher.model};
    if (!clear) {
        memcpy(pending_patterns.router, bssid, 6);
        pending_patterns.channel = status.channel;
    }
    status.saving = true;
    xTaskNotifyGive(storage_task);
}

static void cancel_capture(const char *reason)
{
    status.spectrum.count = status.spectrum.next = 0;
    signatures_cancel(&sig);
    gesture_until = 0;
    stealth_stop(&status.stealth, "signal", now_ms());
    if (prepare || matcher.status.recording) training_message = reason;
    prepare = PATTERN_UNKNOWN;
    pattern_cancel(&matcher);
}

static void process_frame(uint32_t time)
{
    detector_reading_t r = detector_read(&detector, time);
    uint64_t now = now_ms();
    uint64_t sample_ms = now - ((uint32_t)now - time);
    lab_sample(&status.spectrum, &detector, sample_ms);
    stealth_tick(&status.stealth, &r, sample_ms, true);
    if (!r.online || !r.calibrated || status.saving || sig_saving) return;
    if (!status.signature_mismatch && !prepare && !matcher.status.recording && !status.stealth.active) {
        uint32_t previous = sig.status.sequence;
        if (signatures_push(&sig, &r, time)) save_sig();
        if (sig.status.sequence != previous && sig.status.match && sig.status.match <= 3) {
            gesture_until = now + 900;
            gesture_slot = sig.status.match;
            ++gesture_serial;
        }
    }
    if (status.mismatch || sig.status.busy || sig_saving) return;
    if (prepare && now_ms() >= capture_at) {
        if (r.unstable || r.quality < 60 || !pattern_start(&matcher, prepare, time)) {
            training_message = "poor_signal";
        } else training_message = NULL;
        prepare = PATTERN_UNKNOWN;
    }
    if (!prepare && pattern_push(&matcher, &r, time)) persist_patterns(false);
}

static void sample_trace(void)
{
    if (status.uptime < next_point) return;
    next_point = status.uptime + 500;
    const detector_reading_t *r = &status.reading;
    trace[trace_next] = (trace_point_t){.at=status.uptime,
        .activity=r->calibrated && r->online && !r->gap_reset ? (int8_t)r->activity : -1,
        .rssi=r->online ? status.rssi : 0, .pps=(uint8_t)(r->rate_hz + 0.5f)};
    memcpy(trace[trace_next].bands, r->bands, sizeof(r->bands));
    trace_next = (trace_next + 1) % RADAR_TRACE_SIZE;
    if (trace_count < RADAR_TRACE_SIZE) trace_count++;
}

unsigned radar_trace(trace_point_t *out, uint32_t *session)
{
    xSemaphoreTake(model_lock, portMAX_DELAY);
    const unsigned count = trace_count;
    *session = status.session;
    for (unsigned i = 0; i < count; ++i)
        out[i] = trace[(trace_next + RADAR_TRACE_SIZE - count + i) % RADAR_TRACE_SIZE];
    xSemaphoreGive(model_lock);
    return count;
}

// Called with model_lock held. Read stale links as unavailable, never as quiet.
static void refresh(void)
{
    status.uptime = now_ms();
    detector_reading_t r = detector_read(&detector, (uint32_t)status.uptime);
    const char *next = !r.online && status.uptime >= calibration_grace ? "no_signal" :
                       !r.calibrated ? "calibrating" :
                       r.motion ? "motion" : r.changed ? "changed" : "idle";
    if (status.reading.calibrated && (!r.online || !r.calibrated)) cancel_capture("poor_signal");
    status.state = next;
    status.reading = r;
    stealth_tick(&status.stealth, &r, status.uptime, false);
    status.signatures = signatures_read(&sig, (uint32_t)status.uptime);
    if (sig_saving) {
        status.signatures.result = "saving";
        status.signatures.busy = true;
    } else if (sig_error) status.signatures.result = "save_error";
    if (status.signature_mismatch || r.unstable || !r.calibrated || !r.online ||
        status.stealth.active || prepare || matcher.status.recording || status.signatures.busy) {
        status.signatures.match = status.signatures.similarity = 0;
        status.signatures.alert = r.online && r.calibrated && r.motion;
        status.signatures.muted = false;
    }
    status.training = pattern_read(&matcher, (uint32_t)status.uptime);
    status.prep_ms = prepare && capture_at > status.uptime ? capture_at - status.uptime : 0;
    if (prepare) {
        status.training.target = prepare;
        status.training.result = "preparing";
    } else if (status.saving) status.training.result = "saving";
    else if (training_message) status.training.result = training_message;
    if (status.mismatch || status.saving || prepare || status.training.recording || status.signatures.busy ||
        !r.online || !r.calibrated || r.unstable) {
        status.training.match = PATTERN_UNKNOWN;
        status.training.similarity = 0;
    }
    if (status.mismatch) status.training.ready = false;
    activity_log_update(&status.log, status.uptime, &r, pattern_label_name(status.training.match),
                        status.uptime < calibration_grace);
    sample_trace();
}

esp_err_t radar_stealth(int level)
{
    xSemaphoreTake(model_lock, portMAX_DELAY);
    bool ok = false;
    if (!level) {
        stealth_stop(&status.stealth, "stopped", now_ms());
        ok = true;
    } else if (!prepare && !matcher.status.recording && !status.saving && !sig_saving && !sig.status.busy) {
        ok = stealth_start(&status.stealth, &status.reading, level, now_ms());
        if (ok) signatures_cancel(&sig);
    }
    refresh();
    xSemaphoreGive(model_lock);
    return ok ? ESP_OK : ESP_ERR_INVALID_STATE;
}

esp_err_t radar_signature(const char *action, int slot, const char *name)
{
    xSemaphoreTake(model_lock, portMAX_DELAY);
    bool ok = false;
    if (!prepare && !matcher.status.recording && !status.saving && !sig_saving && !status.stealth.active) {
        if (!strcmp(action, "reset") && !sig.status.busy) {
            signatures_init(&sig, NULL);
            sig.status.result = "cleared";
            ok = true;
            save_sig();
        } else if (!status.signature_mismatch && (strcmp(action, "record") ||
                  (status.link_id && status.reading.online && status.reading.calibrated &&
                   !status.reading.unstable && status.reading.quality >= 60 && status.reading.rate_hz >= 10))) {
            ok = signatures_command(&sig, action, slot, name, (uint32_t)now_ms());
            if (ok && !strcmp(action, "clear")) save_sig();
            if (ok && !strcmp(action, "record")) pattern_cancel(&matcher);
        }
        if (ok) sig_error = false;
    }
    refresh();
    xSemaphoreGive(model_lock);
    return ok ? ESP_OK : ESP_ERR_INVALID_STATE;
}

esp_err_t radar_train(const char *action)
{
    esp_err_t err = ESP_ERR_INVALID_STATE;
    xSemaphoreTake(model_lock, portMAX_DELAY);
    bool busy = prepare || matcher.status.recording || sig_saving || sig.status.busy || status.stealth.active;
    if (!status.saving && (prepare || matcher.status.recording) && !strcmp(action, "cancel")) {
        cancel_capture("cancelled");
        err = ESP_OK;
    } else if (!status.saving && !busy && !strcmp(action, "reset")) {
        pattern_reset(&matcher);
        persist_patterns(true);
        err = ESP_OK;
    } else if (!status.saving && !busy && !status.mismatch &&
               status.reading.calibrated && status.reading.online &&
               !status.reading.unstable && status.reading.quality >= 60 &&
               (!strcmp(action, "human") || !strcmp(action, "object"))) {
        pattern_cancel(&matcher);
        signatures_cancel(&sig);
        training_message = NULL;
        prepare = !strcmp(action, "human") ? PATTERN_HUMAN : PATTERN_OBJECT;
        capture_at = now_ms() + 3000;
        err = ESP_OK;
    }
    refresh();
    xSemaphoreGive(model_lock);
    return err;
}

static unsigned feedback(void)
{
    const stealth_t *g = &status.stealth;
    if (g->active) {
        if (status.uptime < g->start) return LIGHT_READY;
        return status.reading.activity * 10 >= g->threshold * 7 ? LIGHT_YELLOW : LIGHT_GREEN;
    }
    if (g->finish && status.uptime - g->finish < 3000) {
        if (!strcmp(g->phase, "detected")) return LIGHT_RED;
        if (!strcmp(g->phase, "clear")) return LIGHT_GREEN;
    }
    return status.uptime < gesture_until ? LIGHT_GESTURE : LIGHT_NORMAL;
}

static void sensor_task(void *arg)
{
    uint32_t published = 0, led_at = 0;
    for (;;) {
        sample_t frame;
        bool have = xQueueReceive(samples, &frame, pdMS_TO_TICKS(50)) == pdTRUE;
        xSemaphoreTake(model_lock, portMAX_DELAY);
        if (have && frame.generation == model_generation) {
            if ((uint32_t)now_ms() - frame.ms < 150 &&
                detector_push(&detector, frame.iq, sizeof(frame.iq), frame.invalid_word, frame.ms)) {
                status.rssi = frame.rssi;
                status.accepted++;
                process_frame(frame.ms);
            } else status.skipped++;
        }
        refresh();
        detector_reading_t r = status.reading;
        const char *match = pattern_label_name(status.training.match);
        unsigned light = feedback();
        bool alert = status.signatures.alert;
        uint32_t serial = gesture_serial;
        unsigned slot = gesture_slot;
        int rssi = status.rssi;
#ifdef RADAR_HOMEKIT
        home_sample_t home = {
            .linked = status.ip[0] != 0, .valid = r.online && r.calibrated && !r.gap_reset,
            .motion = r.motion, .alert = alert, .hold = status.hold,
            .changed = r.changed, .activity = r.activity, .quality = r.quality,
            .calibrating = !strcmp(status.state, "calibrating"),
            .channel = status.channel, .rssi = status.rssi, .rate = (uint16_t)(r.rate_hz + 0.5f),
            .motions = status.log.motion_count, .changes = status.log.change_count,
            .slot = slot, .serial = serial, .gesture_until = gesture_until, .at = status.uptime
        };
#endif
        uint32_t now = (uint32_t)status.uptime;
        xSemaphoreGive(model_lock);
        if (now - led_at >= 100) {
            led_at = now;
            radar_led_feedback(light);
            radar_led_update(&r);
        }
        if (now - published >= 250) {
            published = now;
#ifdef RADAR_HOMEKIT
            radar_homekit_update(&home);
#endif
            radar_mqtt_update(r.online && r.calibrated, r.motion, r.presence, r.changed,
                              r.activity, rssi, r.quality, r.scene_score, match, alert, serial, slot);
        }
    }
}

void radar_snapshot(radar_status_t *out)
{
    xSemaphoreTake(model_lock, portMAX_DELAY);
    *out = status;
    portENTER_CRITICAL(&radio_lock);
    out->skipped += queue_drops;
    portEXIT_CRITICAL(&radio_lock);
    xSemaphoreGive(model_lock);
}

#if CONFIG_RADAR_C3_OLED
// Leave the event and spectrum buffers out of the module worker's stack.
void radar_oled_snapshot(oled_view_t *view)
{
    xSemaphoreTake(model_lock, portMAX_DELAY);
    view->reading = status.reading;
    view->rssi = status.rssi;
    memcpy(view->ip, status.ip, sizeof(view->ip));
    view->calibrating = !strcmp(status.state, "calibrating");
    xSemaphoreGive(model_lock);
}
#elif CONFIG_RADAR_TTGO_DISPLAY
void radar_ttgo_snapshot(ttgo_view_t *view)
{
    _Static_assert(TTGO_POINTS == RADAR_TRACE_SIZE, "Display uses one minute of history");
    // Take one consistent sample for all strips. Release the lock before rendering.
    xSemaphoreTake(model_lock, portMAX_DELAY);
    view->reading = status.reading;
    view->rssi = status.rssi;
    view->channel = status.channel;
    memcpy(view->ip, status.ip, sizeof(view->ip));
    view->calibrating = !strcmp(status.state, "calibrating");
    view->motions = status.log.motion_count;
    view->changes = status.log.change_count;
    unsigned oldest = (trace_next + TTGO_POINTS - trace_count) % TTGO_POINTS;
    unsigned latest = (trace_next + TTGO_POINTS - 1) % TTGO_POINTS;
    view->history_seconds = trace_count ? (trace[latest].at - trace[oldest].at + 500) / 1000 : 0;
    memset(view->activity, -1, sizeof(view->activity));
    for (unsigned i = TTGO_POINTS - trace_count; i < TTGO_POINTS; ++i) {
        const trace_point_t *point = &trace[(trace_next + i) % TTGO_POINTS];
        view->activity[i] = point->activity;
        if (view->page == TTGO_HEAT)
            memcpy(view->bands[i], point->bands, DETECTOR_BANDS);
    }
    xSemaphoreGive(model_lock);
}
#endif

static void calibrate_locked(void)
{
    cancel_capture("cancelled");
    detector_calibrate(&detector);
    calibration_grace = now_ms() + 1200;
    refresh();
}

void radar_calibrate(void)
{
    xSemaphoreTake(model_lock, portMAX_DELAY);
    calibrate_locked();
    xSemaphoreGive(model_lock);
}

#ifdef RADAR_HOMEKIT
bool radar_try_calibrate(void)
{
    xSemaphoreTake(model_lock, portMAX_DELAY);
    bool available = status.ip[0] && status.reading.online && status.reading.calibrated &&
                     !status.saving && !sig_saving && !sig.status.busy && !prepare &&
                     !matcher.status.recording && !status.stealth.active;
    if (available) calibrate_locked();
    xSemaphoreGive(model_lock);
    return available;
}
#endif

static void load_settings(void)
{
    status.sensitivity = 65;
    status.hold = 30;
    nvs_handle_t config;
    if (nvs_open("radar", NVS_READONLY, &config) != ESP_OK) return;
    uint16_t settings;
    if (nvs_get_u16(config, "settings", &settings) == ESP_OK) {
        unsigned sensitivity = settings >> 8, hold = settings & 255;
        if (sensitivity >= 1 && sensitivity <= 100 && hold >= 5 && hold <= 120) {
            status.sensitivity = sensitivity;
            status.hold = hold;
        }
    }
    nvs_close(config);
}

esp_err_t radar_save_settings(uint8_t sensitivity, uint8_t hold)
{
    xSemaphoreTake(model_lock, portMAX_DELAY);
    bool busy = status.stealth.active || sig.status.busy || prepare || matcher.status.recording;
    xSemaphoreGive(model_lock);
    if (busy) return ESP_ERR_INVALID_STATE;
    nvs_handle_t config;
    esp_err_t err = nvs_open("radar", NVS_READWRITE, &config);
    if (err != ESP_OK) return err;
    err = nvs_set_u16(config, "settings", ((uint16_t)sensitivity << 8) | hold);
    if (err == ESP_OK) err = nvs_commit(config);
    nvs_close(config);
    if (err == ESP_OK) {
        xSemaphoreTake(model_lock, portMAX_DELAY);
        status.sensitivity = sensitivity;
        status.hold = hold;
        detector_configure(&detector, sensitivity, hold);
        refresh();
        xSemaphoreGive(model_lock);
    }
    return err;
}

static void set_link(const wifi_ap_record_t *ap, const esp_netif_ip_info_t *addr)
{
    // Invalidate queued samples from the old BSSID even on very fast roaming.
    xSemaphoreTake(model_lock, portMAX_DELAY);
    portENTER_CRITICAL(&radio_lock);
    linked = ap != NULL;
    if (ap) memcpy(bssid, ap->bssid, sizeof(bssid));
    model_generation = ++radio_generation;
    portEXIT_CRITICAL(&radio_lock);
    status.channel = ap ? ap->primary : 0;
    status.link_id = 0;
    uint8_t station[6];
    if (ap && esp_wifi_get_mac(WIFI_IF_STA, station) == ESP_OK) {
        // A non-secret namespace for per-link local settings. Never expose a raw MAC.
        uint32_t key = 2166136261u;
        for (unsigned i = 0; i < 6; ++i) {
            key = (key ^ station[i]) * 16777619u;
            key = (key ^ ap->bssid[i]) * 16777619u;
        }
        status.link_id = (key ^ status.channel) * 16777619u;
        if (!status.link_id) status.link_id = 1;
    }
    check_binding();
    cancel_capture("poor_signal");
    status.rssi = ap ? ap->rssi : 0;
    if (addr) snprintf(status.ip, sizeof(status.ip), IPSTR, IP2STR(&addr->ip));
    else status.ip[0] = 0;
    calibration_grace = ap ? now_ms() + 1200 : 0;
    detector_calibrate(&detector);
    refresh();
    xSemaphoreGive(model_lock);
}

static void set_probes(uint32_t gateway)
{
    if (probes) {
        esp_ping_stop(probes);
        esp_ping_delete_session(probes);
        probes = NULL;
    }
    if (!gateway) return;
    esp_ping_config_t cfg = ESP_PING_DEFAULT_CONFIG();
    cfg.count = 0;
    cfg.interval_ms = 50;
    cfg.timeout_ms = 80;
    cfg.data_size = 16;
    cfg.task_stack_size = 3072;
    ip_addr_set_ip4_u32(&cfg.target_addr, gateway);
    esp_ping_callbacks_t callbacks = {0};
    esp_err_t err = esp_ping_new_session(&cfg, &callbacks, &probes);
    if (err == ESP_OK) err = esp_ping_start(probes);
    if (err != ESP_OK) ESP_LOGW(TAG, "Gateway probes failed: %s", esp_err_to_name(err));
}

void radar_network_down(void)
{
    set_link(NULL, NULL);
    set_probes(0);
}

void radar_network_up(const wifi_ap_record_t *ap, const esp_netif_ip_info_t *ip)
{
    set_link(ap, ip);
    set_probes(ip->gw.addr);
    radar_mqtt_start();
}

void app_main(void)
{
    // Never auto-erase NVS. A device may have other data in the partition.
    esp_err_t err = nvs_flash_init();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "NVS init failed: %s. Back up existing data before recovery.",
                 esp_err_to_name(err));
        return;
    }
    radar_led_init();
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    radar_provision_init();

    model_lock = xSemaphoreCreateMutex();
    samples = xQueueCreate(12, sizeof(sample_t));
    ESP_ERROR_CHECK(model_lock && samples ? ESP_OK : ESP_ERR_NO_MEM);
    load_settings();
    status.session = esp_random();
    load_patterns();
    ESP_ERROR_CHECK(xTaskCreate(persist_task, "radar_storage", 4096, NULL, 3, &storage_task)
                    == pdPASS ? ESP_OK : ESP_ERR_NO_MEM);
    detector_init(&detector, status.sensitivity, status.hold);
    refresh();
    ESP_ERROR_CHECK(xTaskCreate(sensor_task, "radar_sensor", 6656, NULL, 5, NULL)
                    == pdPASS ? ESP_OK : ESP_ERR_NO_MEM);

    esp_netif_t *netif = esp_netif_create_default_wifi_sta();
    ESP_ERROR_CHECK(esp_netif_set_hostname(netif, RADAR_HOST));
    ESP_ERROR_CHECK(esp_netif_create_default_wifi_ap() ? ESP_OK : ESP_ERR_NO_MEM);
    wifi_init_config_t wifi = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&wifi));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    if (mdns_init() == ESP_OK && mdns_hostname_set(RADAR_HOST) == ESP_OK) {
        mdns_service_add("Lolisoft WiFi Radar", "_http", "_tcp", 80, NULL, 0);
    }
    ESP_ERROR_CHECK(esp_wifi_start());
    ESP_ERROR_CHECK(esp_wifi_set_ps(WIFI_PS_NONE));
#if CONFIG_IDF_TARGET_ESP32C6
    // Keep probes on HT20. HE and legacy frames have different pilot layouts.
    ESP_ERROR_CHECK(esp_wifi_set_protocol(WIFI_IF_STA,
                    WIFI_PROTOCOL_11B | WIFI_PROTOCOL_11G | WIFI_PROTOCOL_11N));
#endif
    ESP_ERROR_CHECK(esp_wifi_set_bandwidth(WIFI_IF_STA, WIFI_BW_HT20));
#if CONFIG_IDF_TARGET_ESP32C6
    wifi_csi_config_t csi = {.enable = true, .acquire_csi_ht20 = true};
#else
    // Across legacy and HT frames, use the same 64 complex LLTF bins.
    wifi_csi_config_t csi = {
        .lltf_en = true, .htltf_en = false, .stbc_htltf2_en = false,
        .ltf_merge_en = false, .channel_filter_en = true, .manu_scale = false,
    };
#endif
    ESP_ERROR_CHECK(esp_wifi_set_csi_config(&csi));
    ESP_ERROR_CHECK(esp_wifi_set_csi_rx_cb(on_csi, NULL));
    ESP_ERROR_CHECK(esp_wifi_set_csi(true));
    portal_init();
    sensors_init();
#ifdef RADAR_HOMEKIT
    radar_homekit_start();
#endif
    radar_http_start();
#if CONFIG_RADAR_TTGO_DISPLAY
    radar_ttgo_start();
#endif
}
