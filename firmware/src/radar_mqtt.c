#include "radar_mqtt.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "esp_log.h"
#include "esp_mac.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "mqtt_client.h"

#if __has_include("secrets.h")
#include "secrets.h"
#endif
#ifndef RADAR_MQTT_URI
#define RADAR_MQTT_URI ""
#endif
#ifndef RADAR_MQTT_USERNAME
#define RADAR_MQTT_USERNAME ""
#endif
#ifndef RADAR_MQTT_PASSWORD
#define RADAR_MQTT_PASSWORD ""
#endif

static const char *TAG = "radar_mqtt";
static esp_mqtt_client_handle_t client;
static char device_id[20], state_topic[48], availability_topic[48], gesture_topic[48];

typedef struct {
    bool valid, motion, presence, scene_changed;
    bool alert;
    uint32_t serial;
    unsigned gesture;
    int activity, rssi, quality, scene_score;
    const char *match;  // Permanent label from pattern_label_name().
    int64_t updated_us;
} reading_t;

// Keep only the newest reading. Never allow a broker outage to back up the
// sensor task or replay a backlog of old motion after reconnection.
static portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
static reading_t latest;
static bool connected;
static uint32_t generation;

bool radar_mqtt_ready(void)
{
    portENTER_CRITICAL(&lock);
    bool ready = connected;
    portEXIT_CRITICAL(&lock);
    return ready;
}

void radar_mqtt_update(bool valid, bool motion, bool presence, bool scene_changed,
                       int activity, int rssi, int quality, int scene_score, const char *match,
                       bool alert, uint32_t gesture_serial, unsigned gesture)
{
    if (!RADAR_MQTT_URI[0]) return;
    const reading_t r = {
        .valid = valid, .motion = motion, .presence = presence,
        .scene_changed = scene_changed, .activity = activity, .rssi = rssi,
        .quality = quality, .scene_score = scene_score, .match = match,
        .alert = alert, .serial = gesture_serial, .gesture = gesture,
        .updated_us = esp_timer_get_time(),
    };
    portENTER_CRITICAL(&lock);
    latest = r;
    portEXIT_CRITICAL(&lock);
}

static void on_mqtt(void *arg, esp_event_base_t base, int32_t event, void *data)
{
    if (event != MQTT_EVENT_CONNECTED && event != MQTT_EVENT_DISCONNECTED) return;
    portENTER_CRITICAL(&lock);
    connected = event == MQTT_EVENT_CONNECTED;
    if (connected) ++generation;
    portEXIT_CRITICAL(&lock);
}

static bool discover(void)
{
    static const struct {
        const char *platform, *key, *name, *extra;
    } entities[] = {
        {"binary_sensor", "motion", "Motion", ",\"device_class\":\"motion\""},
        {"binary_sensor", "alert", "Filtered motion", ",\"device_class\":\"motion\""},
        {"binary_sensor", "presence", "Recent motion", ""},
        {"binary_sensor", "scene_changed", "Scene change", ""},
        {"sensor", "activity", "Activity", ",\"state_class\":\"measurement\""},
        {"sensor", "quality", "Sample quality", ",\"entity_category\":\"diagnostic\""},
        {"sensor", "scene_score", "Scene shift", ",\"state_class\":\"measurement\""},
        {"sensor", "match", "Motion pattern match", ""},
        {"sensor", "rssi", "Wi-Fi signal", ",\"device_class\":\"signal_strength\","
                  "\"unit_of_measurement\":\"dBm\",\"entity_category\":\"diagnostic\""},
    };
    char topic[112], payload[640];
    for (size_t i = 0; i < sizeof(entities) / sizeof(entities[0]); ++i) {
        int n = snprintf(topic, sizeof(topic), "homeassistant/%s/%s/%s/config",
                         entities[i].platform, device_id, entities[i].key);
        if (n < 0 || n >= (int)sizeof(topic)) return false;
        n = snprintf(payload, sizeof(payload),
            "{\"name\":\"%s\",\"unique_id\":\"%s_%s\",\"state_topic\":\"%s\","
            "\"availability_topic\":\"%s\",\"expire_after\":10,"
            "\"value_template\":\"{{ value_json.%s }}\","
            "\"device\":{\"identifiers\":[\"%s\"],\"name\":\"Lolisoft WiFi Radar\","
            "\"manufacturer\":\"Lolisoft\",\"model\":\"ESP32 CSI\"}%s}",
            entities[i].name, device_id, entities[i].key, state_topic,
            availability_topic, entities[i].key, device_id, entities[i].extra);
        if (n < 0 || n >= (int)sizeof(payload)) return false;
        if (esp_mqtt_client_publish(client, topic, payload, n, 1, 1) < 0) return false;
    }
    return true;
}

static bool publish_reading(reading_t r)
{
    char payload[224];
    int n = snprintf(payload, sizeof(payload),
        "{\"motion\":\"%s\",\"presence\":\"%s\",\"scene_changed\":\"%s\","
        "\"activity\":%d,\"rssi\":%d,\"quality\":%d,\"scene_score\":%d,\"match\":\"%s\",\"alert\":\"%s\"}",
        r.motion ? "ON" : "OFF", r.presence ? "ON" : "OFF",
        r.scene_changed ? "ON" : "OFF", r.activity, r.rssi, r.quality, r.scene_score, r.match, r.alert ? "ON":"OFF");
    return n > 0 && n < (int)sizeof(payload) &&
           esp_mqtt_client_publish(client, state_topic, payload, n, 0, 0) >= 0;
}

// Only this worker can block on network writes. Discovery is retained, sensor
// data is ephemeral. Update binary transitions promptly and refresh at 1 Hz.
static void publish_task(void *arg)
{
    uint32_t seen = 0, emitted = 0;
    int online = -1;
    int64_t last_sent = 0;
    reading_t previous = {0};
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(200));
        portENTER_CRITICAL(&lock);
        const bool ready = connected;
        const uint32_t current = generation;
        const reading_t r = latest;
        portEXIT_CRITICAL(&lock);
        if (!ready) continue;

        if (seen != current) {
            if (!discover()) {
                vTaskDelay(pdMS_TO_TICKS(3000));
                continue;
            }
            seen = current;
            emitted = r.serial; // Never trigger old gestures on reconnect.
            online = -1;
            continue;  // Read a fresh snapshot after discovery.
        }

        const int64_t now = esp_timer_get_time();
        const bool valid = r.valid && now - r.updated_us < 2500000;
        if (emitted != r.serial) {
            emitted = r.serial;
            if (valid && r.gesture >= 1 && r.gesture <= 3) {
                char code[2] = {(char)('0' + r.gesture), 0};
                esp_mqtt_client_publish(client, gesture_topic, code, 1, 0, 0);
            }
        }
        const bool changed = previous.alert != r.alert || previous.motion != r.motion || previous.presence != r.presence ||
                             previous.scene_changed != r.scene_changed || previous.match != r.match;
        if (valid && (online != 1 || changed || now - last_sent >= 1000000)) {
            if (!publish_reading(r)) continue;
            previous = r;
            last_sent = now;
        }
        if (online != (int)valid &&
            esp_mqtt_client_publish(client, availability_topic,
                                    valid ? "online" : "offline", 0, 1, 1) >= 0) {
            online = valid;
        }
    }
}

void radar_mqtt_start(void)
{
    if (!RADAR_MQTT_URI[0] || client) return;
    if (strncmp(RADAR_MQTT_URI, "mqtt://", 7) != 0) {
        ESP_LOGE(TAG, "Configure an mqtt:// broker on a trusted LAN or leave the URI empty");
        return;
    }
    uint8_t mac[6];
    if (esp_read_mac(mac, ESP_MAC_WIFI_STA) != ESP_OK) {
        ESP_LOGE(TAG, "Cannot read station MAC for MQTT device ID");
        return;
    }
    snprintf(device_id, sizeof(device_id), "radar_%02x%02x%02x%02x%02x%02x",
             mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    snprintf(gesture_topic, sizeof(gesture_topic), "lolisoft/%s/gesture", device_id);
    snprintf(state_topic, sizeof(state_topic), "lolisoft/%s/state", device_id);
    snprintf(availability_topic, sizeof(availability_topic), "lolisoft/%s/availability", device_id);
    const esp_mqtt_client_config_t config = {
        .broker.address.uri = RADAR_MQTT_URI,
        .credentials.client_id = device_id,
        .credentials.username = RADAR_MQTT_USERNAME[0] ? RADAR_MQTT_USERNAME : NULL,
        .credentials.authentication.password = RADAR_MQTT_PASSWORD[0] ? RADAR_MQTT_PASSWORD : NULL,
        .session.keepalive = 15,
        .session.last_will = {
            .topic = availability_topic, .msg = "offline", .qos = 1, .retain = 1,
        },
        .network.reconnect_timeout_ms = 5000,
        .network.timeout_ms = 3000,
        .outbox.limit = 8192,
    };
    client = esp_mqtt_client_init(&config);
    if (client && esp_mqtt_client_register_event(client, MQTT_EVENT_ANY, on_mqtt, NULL) == ESP_OK &&
        esp_mqtt_client_start(client) == ESP_OK &&
        xTaskCreate(publish_task, "radar_mqtt", 4608, NULL, 2, NULL) == pdPASS) {
        ESP_LOGI(TAG, "Local MQTT enabled for %s", device_id);
        return;
    }
    ESP_LOGE(TAG, "MQTT initialization failed, local sensing continues");
    if (client) esp_mqtt_client_destroy(client);
    client = NULL;
}
