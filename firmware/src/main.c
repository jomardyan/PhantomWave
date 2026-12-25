#include "radar.h"
#include "provision.h"
#include "portal.h"
#include "radar_mqtt.h"
#include "radar_led.h"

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
    int8_t iq[128];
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
    if (!info || !info->buf || info->len < sizeof(s.iq) || info->rx_ctrl.cwb) return;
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
    memcpy(s.iq, info->buf, sizeof(s.iq));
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
        if (nvs_get_blob(config, "examples", &saved_patterns, &size) != ESP_OK ||
            size != sizeof(saved_patterns) || !pattern_model_valid(&saved_patterns.model)) {
            memset(&saved_patterns, 0, sizeof(saved_patterns));
        }
        nvs_close(config);
    }
    pattern_init(&matcher, saved_patterns.channel ? &saved_patterns.model : NULL);
}

static void check_binding(void)
{
    status.mismatch = status.channel && saved_patterns.channel &&
        (saved_patterns.channel != status.channel || memcmp(saved_patterns.router, bssid, 6));
}

static void persist_task(void *arg)
{
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        nvs_handle_t config;
        esp_err_t err = nvs_open("radar", NVS_READWRITE, &config);
        if (err == ESP_OK) {
            err = nvs_set_blob(config, "examples", &pending_patterns, sizeof(pending_patterns));
            if (err == ESP_OK) err = nvs_commit(config);
            nvs_close(config);
        }
        xSemaphoreTake(model_lock, portMAX_DELAY);
        if (err == ESP_OK) {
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
    if (prepare || matcher.status.recording) training_message = reason;
    prepare = PATTERN_UNKNOWN;
    pattern_cancel(&matcher);
}

static void process_frame(uint32_t time)
{
    detector_reading_t r = detector_read(&detector, time);
    if (!r.online || !r.calibrated || status.mismatch || status.saving) return;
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
    status.training = pattern_read(&matcher, (uint32_t)status.uptime);
    status.prep_ms = prepare && capture_at > status.uptime ? capture_at - status.uptime : 0;
    if (prepare) {
        status.training.target = prepare;
        status.training.result = "preparing";
    } else if (status.saving) status.training.result = "saving";
    else if (training_message) status.training.result = training_message;
    if (status.mismatch || status.saving || prepare || status.training.recording ||
        !r.online || !r.calibrated || r.unstable) {
        status.training.match = PATTERN_UNKNOWN;
        status.training.similarity = 0;
    }
    if (status.mismatch) status.training.ready = false;
    activity_log_update(&status.log, status.uptime, &r, pattern_label_name(status.training.match),
                        status.uptime < calibration_grace);
    sample_trace();
}

esp_err_t radar_train(const char *action)
{
    esp_err_t err = ESP_ERR_INVALID_STATE;
    xSemaphoreTake(model_lock, portMAX_DELAY);
    bool busy = prepare || matcher.status.recording;
    if (!status.saving && !strcmp(action, "cancel")) {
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
        training_message = NULL;
        prepare = !strcmp(action, "human") ? PATTERN_HUMAN : PATTERN_OBJECT;
        capture_at = now_ms() + 3000;
        err = ESP_OK;
    }
    refresh();
    xSemaphoreGive(model_lock);
    return err;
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
        int rssi = status.rssi;
        uint32_t now = (uint32_t)status.uptime;
        xSemaphoreGive(model_lock);
        if (now - led_at >= 100) {
            led_at = now;
            radar_led_update(&r);
        }
        if (now - published >= 250) {
            published = now;
            radar_mqtt_update(r.online && r.calibrated, r.motion, r.presence, r.changed,
                              r.activity, rssi, r.quality, r.scene_score, match);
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

void radar_calibrate(void)
{
    xSemaphoreTake(model_lock, portMAX_DELAY);
    cancel_capture("cancelled");
    detector_calibrate(&detector);
    calibration_grace = now_ms() + 1200;
    refresh();
    xSemaphoreGive(model_lock);
}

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
    radar_http_start();
    if (mdns_init() == ESP_OK && mdns_hostname_set(RADAR_HOST) == ESP_OK) {
        mdns_service_add("Lolisoft WiFi Radar", "_http", "_tcp", 80, NULL, 0);
    }
    ESP_ERROR_CHECK(esp_wifi_start());
    ESP_ERROR_CHECK(esp_wifi_set_ps(WIFI_PS_NONE));
    ESP_ERROR_CHECK(esp_wifi_set_bandwidth(WIFI_IF_STA, WIFI_BW_HT20));
    // Across legacy and HT frames, use the same 64 complex LLTF bins.
    wifi_csi_config_t csi = {
        .lltf_en = true, .htltf_en = false, .stbc_htltf2_en = false,
        .ltf_merge_en = false, .channel_filter_en = true, .manu_scale = false,
    };
    ESP_ERROR_CHECK(esp_wifi_set_csi_config(&csi));
    ESP_ERROR_CHECK(esp_wifi_set_csi_rx_cb(on_csi, NULL));
    ESP_ERROR_CHECK(esp_wifi_set_csi(true));
    portal_init();
}
