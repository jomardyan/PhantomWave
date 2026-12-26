#include "radar.h"
#include "portal.h"
#include "radar_led.h"
#include "radar_mqtt.h"
#ifdef RADAR_HOMEKIT
#include "radar_homekit.h"
#endif
#include "system_monitor.h"
#include "sensors.h"

#include <inttypes.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

#include "cJSON.h"
#include "esp_app_desc.h"
#include "esp_http_server.h"
#include "esp_timer.h"
#include "sdkconfig.h"

#include "radar_target.h"

#define MAX_CLIENTS 6

extern const unsigned char dashboard_start[] asm("_binary_dashboard_html_gz_start");
extern const unsigned char dashboard_end[] asm("_binary_dashboard_html_gz_end");

// Both request handlers and queued work run on the same HTTP server task.
static httpd_handle_t server;
static atomic_bool send_pending;
static char json[10240];
// Serialized HTTP handlers share one snapshot, keeping the ring buffers off the stack.
static radar_status_t s;
static trace_point_t trace_copy[RADAR_TRACE_SIZE];
static char settings_action, training_action, led_action, signature_action, stealth_action, sensor_action;
#ifdef RADAR_HOMEKIT
static char homekit_action;
#endif

static size_t render_status(void)
{
    radar_snapshot(&s);
    portal_status_t setup;
    portal_status(&setup);
    const detector_reading_t *r = &s.reading;
    size_t written = 0;
    // User-set labels are restricted to the signature model's ASCII allowlist.
#define APPEND(...) do {                                                      \
        int n = snprintf(json + written, sizeof(json) - written, __VA_ARGS__); \
        if (n < 0 || (size_t)n >= sizeof(json) - written) return 0;            \
        written += n;                                                         \
    } while (0)
    APPEND("{\"uptime\":%" PRIu64 ",\"state\":\"%s\",\"progress\":%u,"
           "\"activity\":%u,\"threshold\":%u,\"sensitivity\":%u,\"hold\":%u,"
           "\"presence\":%s,\"rssi\":%d,\"pps\":%u,\"channel\":%u,"
           "\"board\":\"" RADAR_BOARD "\",\"ip\":\"%s\",\"hotspot\":\"%s\",\"bins\":[",
           s.uptime, s.state, r->progress, r->activity, r->threshold, s.sensitivity,
           s.hold, r->presence ? "true" : "false", s.rssi, (unsigned)(r->rate_hz + 0.5f),
           s.channel, s.ip, setup.active ? setup.ssid : "");
    for (unsigned i = 0; i < DETECTOR_BANDS; ++i) {
        APPEND("%s%u", i ? "," : "", r->bands[i]);
    }
    const pattern_status_t *p = &s.training;
    radar_led_status_t led = radar_led_status();
    const activity_log_t *l = &s.log;
    APPEND("],\"version\":\"%s\",\"session\":%" PRIu32 ",\"quality\":%u,\"unstable\":%s,"
           "\"activeBands\":%u,\"sceneScore\":%u,\"sceneChanged\":%s,\"calibrationSamples\":%u,"
           "\"accepted\":%" PRIu32 ",\"skipped\":%" PRIu32 ",",
           esp_app_get_description()->version, s.session, r->quality,
           r->unstable ? "true":"false", r->active_bands, r->scene_score,
           r->changed ? "true":"false", r->calibration_samples, s.accepted, s.skipped);
    APPEND("\"stats\":{\"motions\":%" PRIu32 ",\"changes\":%" PRIu32
           ",\"motionMs\":%" PRIu64 ",\"activeMs\":%" PRIu64 ",\"lastMotion\":",
           l->motion_count, l->change_count, l->motion_ms, l->active_ms);
    if (l->has_motion) { APPEND("%" PRIu64, l->last_motion_ms); }
    else { APPEND("null"); }
    APPEND("},\"led\":{\"supported\":%s,\"ok\":%s,\"testing\":%s,\"mode\":\"%s\","
           "\"pin\":%u,\"brightness\":%u,\"heat\":%u,\"red\":%u,\"green\":%u,\"blue\":%u},",
           led.supported ? "true":"false", led.ok ? "true":"false", led.testing ? "true":"false",
           led.mode ? led.mode : "unavailable", led.pin, led.brightness, led.heat, led.red, led.green, led.blue);
    APPEND("\"mqtt\":%s,", radar_mqtt_ready() ? "true":"false");
#ifdef RADAR_HOMEKIT
    radar_homekit_status_t h = radar_homekit_status();
    // Only the generated accessory name belongs on the LAN. Never include a
    // pairing code, controller details or user-assigned Home labels.
    const char *name = h.accessory;
    const size_t prefix = sizeof("WiFi Radar ") - 1;
    if (strncmp(name, "WiFi Radar ", prefix) || name[prefix + 4] ||
        strspn(name + prefix, "0123456789ABCDEF") != 4) name = "";
    APPEND("\"homekit\":{\"paired\":%s,\"ready\":%s,\"display\":%s,\"filter\":%s,"
           "\"motion\":%s,\"occupied\":%s,\"valid\":%s,\"alerts\":%s,\"strong\":%s,"
           "\"changed\":%s,\"rotate\":%s,\"calibrating\":%s,\"page\":%d,"
           "\"rotateSeconds\":%u,\"strongThreshold\":%u,\"accessory\":\"%s\"},",
           h.paired ? "true":"false", h.ready ? "true":"false", h.display ? "true":"false",
           h.filter ? "true":"false", h.motion ? "true":"false", h.occupied ? "true":"false",
           h.valid ? "true":"false", h.alerts ? "true":"false", h.strong ? "true":"false",
           h.changed ? "true":"false", h.rotate ? "true":"false", h.calibrating ? "true":"false",
           h.page, h.rotate_seconds, h.strong_threshold, name);
#endif
    const stealth_t *g = &s.stealth;
    APPEND("\"linkId\":\"%08" PRIx32 "\",\"stealth\":{\"active\":%s,\"phase\":\"%s\","
           "\"round\":%" PRIu32 ",\"remainingMs\":%" PRIu32 ",\"level\":%u,\"threshold\":%u,"
           "\"score\":%u,\"peak\":%u},",
           s.link_id, g->active ? "true":"false", g->phase ? g->phase : "idle", g->round,
           g->remaining_ms, g->level, g->threshold, g->score, g->peak);
    const signatures_status_t *q = &s.signatures;
    APPEND("\"signatures\":{\"result\":\"%s\",\"busy\":%s,\"slot\":%u,\"progress\":%u,"
           "\"match\":%u,\"similarity\":%u,\"alert\":%s,\"muted\":%s,\"mismatch\":%s,"
           "\"sequence\":%" PRIu32 ",\"suppressed\":%" PRIu32 ",\"names\":[",
           q->result ? q->result : "idle", q->busy ? "true":"false", q->slot, q->progress,
           q->match, q->similarity, q->alert ? "true":"false", q->muted ? "true":"false",
           s.signature_mismatch ? "true":"false", q->sequence, q->suppressed);
    for (unsigned j = 0; j < SIGNATURE_SLOTS; ++j) APPEND("%s\"%.20s\"", j ? ",":"", q->names[j]);
    APPEND("],\"counts\":[");
    for (unsigned j = 0; j < SIGNATURE_SLOTS; ++j) APPEND("%s%u", j ? ",":"", q->counts[j]);
    APPEND("]},\"fingerprint\":");
    const spectrum_t *spectrum = &s.spectrum;
    bool fresh = r->calibrated && r->online && !r->gap_reset && spectrum->count;
    if (fresh) {
        APPEND("[");
        for (unsigned j = 0; j < DETECTOR_BANDS; ++j) APPEND("%s%u",j ? ",":"",spectrum->fingerprint[j]);
        APPEND("]");
    } else { APPEND("null"); }
    APPEND(",\"micro\":[");
    bool first = true;
    for (unsigned j = 0; fresh && j < spectrum->count; ++j) {
        micro_sample_t m = spectrum->samples[(spectrum->next + MICRO_CAPACITY - spectrum->count + j) % MICRO_CAPACITY];
        if (s.uptime - m.at > 1050) continue;
        APPEND("%s[%" PRIu64 ",%d]", first ? "":",", m.at, m.value);
        first = false;
    }
    APPEND("],\"training\":{\"human\":%u,\"object\":%u,\"ready\":%s,\"mismatch\":%s,"
           "\"result\":\"%s\",\"target\":\"%s\",\"progress\":%u,\"prepMs\":%u,"
           "\"match\":\"%s\",\"similarity\":%u},\"events\":[",
           p->human_count, p->object_count, p->ready ? "true":"false", s.mismatch ? "true":"false",
           p->result ? p->result : "idle", pattern_label_name(p->target), p->progress, s.prep_ms,
           pattern_label_name(p->match), p->similarity);
    for (unsigned i = 0; i < l->event_count; ++i) {
        activity_event_t e = l->events[i];
        APPEND("%s{\"id\":%" PRIu32 ",\"at\":%" PRIu64 ",\"type\":\"%s\",\"peak\":%u,"
               "\"duration\":%" PRIu64 ",\"match\":\"%s\",\"interrupted\":%s",
               i ? "," : "", e.id, e.at, e.type, e.peak, e.duration_ms,
               e.match ? e.match : "unknown", e.interrupted ? "true":"false");
        if (!strcmp(e.type, "motion")) {
            APPEND(",\"pulses\":%u,\"dna\":[", e.pulses);
            for (unsigned j = 0; j < DETECTOR_BANDS; ++j) APPEND("%s%u", j ? ",":"", e.dna[j]);
            APPEND("]");
        }
        APPEND("}");
    }
    APPEND("]}");
#undef APPEND
    return written;
}

static esp_err_t dashboard_get(httpd_req_t *req)
{
    if (portal_request(req) && !radar_same_origin(req))
        return portal_not_found(req, HTTPD_404_NOT_FOUND);
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    httpd_resp_set_hdr(req, "Content-Encoding", "gzip");
    httpd_resp_set_hdr(req, "X-Frame-Options", "DENY");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_send(req, (const char *)dashboard_start, dashboard_end - dashboard_start);
}

static esp_err_t system_get(httpd_req_t *req)
{
    if (portal_request(req) || !radar_same_origin(req)) return httpd_resp_send_404(req);
    radar_snapshot(&s);
    size_t len = system_monitor_json(json, sizeof(json), s.session);
    if (!len) return httpd_resp_send_500(req);
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_send(req, json, len);
}

static esp_err_t sensors_get(httpd_req_t *req)
{
    if (portal_request(req) || !radar_same_origin(req)) return httpd_resp_send_404(req);
    radar_snapshot(&s);
    size_t len = sensors_json(json, sizeof(json), s.session);
    if (!len) return httpd_resp_send_500(req);
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_send(req, json, len);
}

static esp_err_t status_get(httpd_req_t *req)
{
    if (portal_request(req) || !radar_same_origin(req)) return httpd_resp_send_404(req);
    size_t len = render_status();
    if (!len) return httpd_resp_send_500(req);
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_send(req, json, len);
}

// Prefill the first minute on page load. Invalid measurements use -1 for
// activity and 0 for RSSI, so clients can draw a gap instead of false quiet.
static esp_err_t history_get(httpd_req_t *req)
{
    if (portal_request(req) || !radar_same_origin(req)) return httpd_resp_send_404(req);
    uint32_t session;
    unsigned count = radar_trace(trace_copy, &session);
    size_t written = snprintf(json, sizeof(json), "{\"session\":%" PRIu32 ",\"points\":[", session);
    for (unsigned i = 0; i < count; ++i) {
        const trace_point_t t = trace_copy[i];
        int n = snprintf(json + written, sizeof(json) - written,
                         "%s[%" PRIu64 ",%d,%d,%u]", i ? "," : "", t.at, t.activity, t.rssi, t.pps);
        if (n < 0 || (size_t)n + 2 >= sizeof(json) - written) return httpd_resp_send_500(req);
        written += n;
    }
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    // Send parallel rows from the same atomic snapshot. Reuse the status
    // buffer between chunks without holding the detector lock during I/O.
    if (httpd_resp_send_chunk(req, json, written) != ESP_OK) return ESP_FAIL;
    written = snprintf(json, sizeof(json), "],\"heat\":[");
    for (unsigned i = 0; i < count; ++i) {
        if (written + DETECTOR_BANDS * 4 + 8 >= sizeof(json)) {
            if (httpd_resp_send_chunk(req, json, written) != ESP_OK) return ESP_FAIL;
            written = 0;
        }
        if (i) json[written++] = ',';
        if (trace_copy[i].activity < 0) {
            memcpy(json + written, "null", 4);
            written += 4;
            continue;
        }
        json[written++] = '[';
        for (unsigned j = 0; j < DETECTOR_BANDS; ++j) {
            int n = snprintf(json + written, sizeof(json) - written, "%s%u",
                             j ? "," : "", trace_copy[i].bands[j]);
            if (n < 0 || n > 4) return ESP_FAIL;
            written += n;
        }
        json[written++] = ']';
    }
    memcpy(json + written, "]}", 2);
    if (httpd_resp_send_chunk(req, json, written + 2) != ESP_OK) return ESP_FAIL;
    return httpd_resp_send_chunk(req, NULL, 0);
}

// Browser clients must use the device's IP or mDNS name, with matching Origin.
// Non-browser clients can omit Origin. This is a local-network API, not auth.
bool radar_same_origin(httpd_req_t *req)
{
    char host[64], origin[80], expected[80];
    if (httpd_req_get_hdr_value_str(req, "Host", host, sizeof(host)) != ESP_OK) return false;
    snprintf(expected, sizeof(expected), "http://%s", host);
    if (httpd_req_get_hdr_value_len(req, "Origin") &&
        (httpd_req_get_hdr_value_str(req, "Origin", origin, sizeof(origin)) != ESP_OK ||
         strcasecmp(origin, expected))) return false;
    char *port = strchr(host, ':');
    if (port) {
        if (strcmp(port, ":80")) return false;
        *port = '\0';
    }
    if (portal_request(req)) return !strcmp(host, "192.168.4.1");
    radar_snapshot(&s);
    return !strcasecmp(host, RADAR_HOST ".local") || !strcasecmp(host, RADAR_HOST) ||
           (s.ip[0] && !strcmp(host, s.ip));
}

static bool integer_in_range(cJSON *item, int min, int max)
{
    return cJSON_IsNumber(item) && item->valuedouble == item->valueint &&
           item->valueint >= min && item->valueint <= max;
}

#ifdef RADAR_HOMEKIT
static esp_err_t homekit_command(cJSON *root)
{
    if (!cJSON_IsObject(root) || cJSON_GetArraySize(root) != 1) return ESP_ERR_INVALID_ARG;
    cJSON *item = root->child;
    const char *key = item->string;
    home_control_id_t control;
    int value;
    if (cJSON_IsBool(item)) {
        value = cJSON_IsTrue(item);
        if (!strcmp(key, "display")) control = HOME_DISPLAY;
        else if (!strcmp(key, "filter")) control = HOME_FILTER;
        else if (!strcmp(key, "alerts")) control = HOME_ALERTS;
        else if (!strcmp(key, "rotate")) control = HOME_ROTATE;
        else if (!strcmp(key, "calibrate") && value) control = HOME_CALIBRATE;
        else return ESP_ERR_INVALID_ARG;
    } else {
        if (!strcmp(key, "page") && integer_in_range(item, 0, 2)) control = HOME_PAGE;
        else if (!strcmp(key, "rotateSeconds") && integer_in_range(item, 5, 120)) control = HOME_INTERVAL;
        else if (!strcmp(key, "strongThreshold") && integer_in_range(item, 1, 100)) control = HOME_THRESHOLD;
        else return ESP_ERR_INVALID_ARG;
        value = item->valueint;
    }
    return radar_homekit_set(control, value) ? ESP_OK : ESP_ERR_INVALID_STATE;
}
#endif

static esp_err_t sensor_command(cJSON *root, const char **error)
{
    if (!cJSON_IsObject(root)) return ESP_ERR_INVALID_ARG;
    cJSON *id = cJSON_GetObjectItemCaseSensitive(root, "slot");
    if (!integer_in_range(id, 1, SENSOR_SLOTS)) return ESP_ERR_INVALID_ARG;
    unsigned slot = id->valueint - 1;
    int fields = cJSON_GetArraySize(root);
    if (fields == 2) {
        cJSON *on = cJSON_GetObjectItemCaseSensitive(root, "on");
        if (cJSON_IsBool(on)) return sensors_write(slot, cJSON_IsTrue(on), error);
        if (cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(root, "remove")))
            return sensors_set(slot, NULL, error);
    }
    if (fields != 9) return ESP_ERR_INVALID_ARG;
    const char *type = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "type"));
    const char *name = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "name"));
    cJSON *pin = cJSON_GetObjectItemCaseSensitive(root, "pin");
    cJSON *scl = cJSON_GetObjectItemCaseSensitive(root, "pin2");
    cJSON *address = cJSON_GetObjectItemCaseSensitive(root, "address");
    cJSON *interval = cJSON_GetObjectItemCaseSensitive(root, "interval");
    cJSON *enabled = cJSON_GetObjectItemCaseSensitive(root, "enabled");
    cJSON *invert = cJSON_GetObjectItemCaseSensitive(root, "invert");
    if (!type || !name || strlen(name) > SENSOR_NAME_MAX ||
        !integer_in_range(pin, 0, 63) || !integer_in_range(scl, 0, 63) ||
        !integer_in_range(address, 0, 127) || !integer_in_range(interval, 1, 60) ||
        !cJSON_IsBool(enabled) || !cJSON_IsBool(invert)) return ESP_ERR_INVALID_ARG;
    sensor_config_t cfg = {
        .pin = pin->valueint, .scl = scl->valueint, .address = address->valueint,
        .interval = interval->valueint, .enabled = cJSON_IsTrue(enabled), .invert = cJSON_IsTrue(invert)
    };
    for (unsigned i = 1; i < SENSOR_TYPES; ++i)
        if (!strcmp(type, sensor_names[i])) cfg.type = i;
    strcpy(cfg.name, name);
    return sensors_set(slot, &cfg, error);
}

static esp_err_t sensor_error(httpd_req_t *req, const char *status, const char *message)
{
    // Error strings are fixed messages. Never echo user input into JSON.
    httpd_resp_set_status(req, status);
    httpd_resp_set_type(req, "application/json");
    snprintf(json, sizeof(json), "{\"ok\":false,\"error\":\"%s\"}", message);
    return httpd_resp_sendstr(req, json);
}

static esp_err_t post(httpd_req_t *req)
{
    bool sensor = req->user_ctx == &sensor_action;
    if (portal_request(req) || !radar_same_origin(req)) {
        if (sensor) sensor_error(req, "403 Forbidden", "Use the device address");
        else {
            httpd_resp_set_status(req, "403 Forbidden");
            httpd_resp_sendstr(req, "Use the device address");
        }
        return ESP_FAIL;
    }
    char type[64], body[256];
    if (httpd_req_get_hdr_value_str(req, "Content-Type", type, sizeof(type)) != ESP_OK ||
        strncasecmp(type, "application/json", 16) || (type[16] && type[16] != ';') ||
        req->content_len < 2 || req->content_len >= (sensor ? sizeof(body) : 128)) {
        if (sensor) sensor_error(req, "400 Bad Request", "Expected a small JSON object");
        else httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Expected a small JSON object");
        return ESP_FAIL;
    }
    size_t offset = 0;
    while (offset < req->content_len) {
        int got = httpd_req_recv(req, body + offset, req->content_len - offset);
        if (got <= 0) return ESP_FAIL;
        offset += got;
    }
    body[offset] = 0;
    // All supported commands use flat objects. Reject nesting before parsing.
    char *first = strchr(body, '{');
    if (!first || strchr(first + 1, '{') || strchr(body, '[') || strchr(body, '\\') || strlen(body) != offset) {
        if (sensor) return sensor_error(req, "400 Bad Request", "Invalid JSON object");
        return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Invalid JSON object");
    }
    cJSON *root = cJSON_ParseWithOpts(body, NULL, true);
    bool valid = cJSON_IsObject(root);
    esp_err_t saved = ESP_OK;
    if (sensor) {
        const char *error = NULL;
        saved = sensor_command(root, &error);
        if (saved != ESP_OK) {
            cJSON_Delete(root);
            if (saved == ESP_ERR_INVALID_ARG)
                return sensor_error(req, "400 Bad Request", error ? error : "Invalid module command");
            if (saved == ESP_ERR_INVALID_STATE) return sensor_error(req, "409 Conflict", error);
            return sensor_error(req, "500 Internal Server Error", error ? error : "Sensor worker unavailable");
        }
#ifdef RADAR_HOMEKIT
    } else if (req->user_ctx == &homekit_action) {
        saved = homekit_command(root);
        valid = saved != ESP_ERR_INVALID_ARG;
#endif
    } else if (req->user_ctx == &led_action) {
        cJSON *test = cJSON_GetObjectItemCaseSensitive(root, "test");
        cJSON *pin = cJSON_GetObjectItemCaseSensitive(root, "pin");
        cJSON *brightness = cJSON_GetObjectItemCaseSensitive(root, "brightness");
        if (test) {
            valid = valid && cJSON_IsTrue(test) && cJSON_GetArraySize(root) == 1;
            if (valid) saved = radar_led_test();
        } else {
            valid = valid && cJSON_GetArraySize(root) == 2 && integer_in_range(brightness, 0, 100) &&
                    (integer_in_range(pin, 38, 38) || integer_in_range(pin, 48, 48));
            if (valid) saved = radar_led_configure(pin->valueint, brightness->valueint);
        }
    } else if (req->user_ctx == &stealth_action) {
        cJSON *level = cJSON_GetObjectItemCaseSensitive(root, "level");
        valid = valid && cJSON_GetArraySize(root) == 1 && integer_in_range(level, 0, 3);
        if (valid) saved = radar_stealth(level->valueint);
    } else if (req->user_ctx == &signature_action) {
        const char *action = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "action"));
        cJSON *slot = cJSON_GetObjectItemCaseSensitive(root, "slot");
        const char *name = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "name"));
        int fields = cJSON_GetArraySize(root);
        valid = valid && action &&
                ((fields == 1 && (!strcmp(action, "cancel") || !strcmp(action, "reset"))) ||
                 (integer_in_range(slot, 1, SIGNATURE_SLOTS) &&
                 ((fields == 2 && !strcmp(action, "clear")) ||
                  (fields == 3 && !strcmp(action, "record") && name && *name &&
                   strlen(name) <= SIGNATURE_NAME_MAX &&
                   strspn(name, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 _-") == strlen(name)))));
        if (valid) saved = radar_signature(action, slot ? slot->valueint : 0, name ? name : "");
    } else if (req->user_ctx == &training_action) {
        const char *action = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "action"));
        valid = valid && cJSON_GetArraySize(root) == 1 && action &&
                (!strcmp(action, "human") || !strcmp(action, "object") ||
                 !strcmp(action, "cancel") || !strcmp(action, "reset"));
        if (valid) saved = radar_train(action);
    } else if (req->user_ctx == &settings_action) {
        cJSON *sensitivity = cJSON_GetObjectItemCaseSensitive(root, "sensitivity");
        cJSON *hold = cJSON_GetObjectItemCaseSensitive(root, "hold");
        valid = valid && cJSON_GetArraySize(root) == 2 &&
                integer_in_range(sensitivity, 1, 100) && integer_in_range(hold, 5, 120);
        if (valid) saved = radar_save_settings(sensitivity->valueint, hold->valueint);
    } else {
        valid = valid && !root->child;
        if (valid) radar_calibrate();
    }
    cJSON_Delete(root);
    if (!valid) return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Invalid command");
    if (saved == ESP_ERR_INVALID_STATE || saved == ESP_ERR_NOT_SUPPORTED) {
        httpd_resp_set_status(req, "409 Conflict");
        httpd_resp_set_type(req, "application/json");
        return httpd_resp_sendstr(req, "{\"ok\":false,\"error\":\"Action unavailable\"}");
    }
    if (saved != ESP_OK) return httpd_resp_send_500(req);
    httpd_resp_set_type(req, "application/json");
    return httpd_resp_sendstr(req, "{\"ok\":true}");
}

static esp_err_t websocket(httpd_req_t *req)
{
    // The stream only sends telemetry. Control frames are handled by HTTPD.
    if (req->method == HTTP_GET && !portal_request(req) && radar_same_origin(req) &&
        httpd_ws_get_fd_info(server, httpd_req_to_sockfd(req)) == HTTPD_WS_CLIENT_WEBSOCKET)
        return ESP_OK;
    return ESP_FAIL;
}

static void publish(void *arg)
{
    size_t count = MAX_CLIENTS;
    int clients[MAX_CLIENTS];
    httpd_ws_frame_t frame = {.type = HTTPD_WS_TYPE_TEXT, .payload = (uint8_t *)json};
    if (httpd_get_client_list(server, &count, clients) == ESP_OK) {
        for (size_t i = 0; i < count; ++i) {
            int fd = clients[i];
            if (httpd_ws_get_fd_info(server, fd) != HTTPD_WS_CLIENT_WEBSOCKET) continue;
            if (!frame.len) frame.len = render_status();
            if (frame.len && httpd_ws_send_frame_async(server, fd, &frame) != ESP_OK) {
                httpd_sess_trigger_close(server, fd);
            }
        }
    }
    atomic_store(&send_pending, false);
}

static void schedule_publish(void *arg)
{
    if (!atomic_exchange(&send_pending, true) &&
        httpd_queue_work(server, publish, NULL) != ESP_OK) atomic_store(&send_pending, false);
}

void radar_http_start(void)
{
    static const httpd_uri_t routes[] = {
        {.uri = "/", .method = HTTP_GET, .handler = dashboard_get},
        {.uri = "/api/status", .method = HTTP_GET, .handler = status_get},
        {.uri = "/api/system", .method = HTTP_GET, .handler = system_get},
        {.uri = "/api/sensors", .method = HTTP_GET, .handler = sensors_get},
        {.uri = "/api/sensors", .method = HTTP_POST, .handler = post, .user_ctx = &sensor_action},
        {.uri = "/api/history", .method = HTTP_GET, .handler = history_get},
        {.uri = "/api/settings", .method = HTTP_POST, .handler = post, .user_ctx = (void *)&settings_action},
        {.uri = "/api/train", .method = HTTP_POST, .handler = post, .user_ctx = (void *)&training_action},
        {.uri = "/api/led", .method = HTTP_POST, .handler = post, .user_ctx = &led_action},
#ifdef RADAR_HOMEKIT
        {.uri = "/api/homekit", .method = HTTP_POST, .handler = post, .user_ctx = &homekit_action},
#endif
        {.uri = "/api/signatures", .method = HTTP_POST, .handler = post, .user_ctx = &signature_action},
        {.uri = "/api/stealth", .method = HTTP_POST, .handler = post, .user_ctx = &stealth_action},
        {.uri = "/api/calibrate", .method = HTTP_POST, .handler = post},
        {.uri = "/ws", .method = HTTP_GET, .handler = websocket, .is_websocket = true},
        {.uri = "/api/setup/status", .method = HTTP_GET, .handler = portal_status_get},
        {.uri = "/api/setup/scan", .method = HTTP_GET, .handler = portal_scan_get},
        {.uri = "/api/setup/wifi", .method = HTTP_POST, .handler = portal_wifi_post},
        {.uri = "/api/setup/start", .method = HTTP_POST, .handler = portal_start_post},
        {.uri = "/api/setup/stop", .method = HTTP_POST, .handler = portal_stop_post},
    };
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.stack_size = 9216;
    config.max_open_sockets = MAX_CLIENTS;
    config.max_uri_handlers = sizeof(routes) / sizeof(*routes);
    config.lru_purge_enable = true;
    config.send_wait_timeout = 2;
    config.recv_wait_timeout = 3;
    ESP_ERROR_CHECK(httpd_start(&server, &config));
    for (size_t i = 0; i < config.max_uri_handlers; ++i) {
        ESP_ERROR_CHECK(httpd_register_uri_handler(server, &routes[i]));
    }
    ESP_ERROR_CHECK(httpd_register_err_handler(server, HTTPD_404_NOT_FOUND, portal_not_found));
    esp_timer_handle_t ticker;
    esp_timer_create_args_t timer = {.callback = schedule_publish, .name = "stream"};
    ESP_ERROR_CHECK(esp_timer_create(&timer, &ticker));
    ESP_ERROR_CHECK(esp_timer_start_periodic(ticker, 250000));
}
