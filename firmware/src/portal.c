#include "portal.h"
#include "portal_dns.h"
#include "provision.h"
#include "radar.h"

#include <stdio.h>
#include <string.h>

#include "driver/gpio.h"
#include "radar_target.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

typedef struct { char ssid[33], password[65]; } network_t;
typedef enum { STA_DOWN, STA_JOINED, STA_GOT_IP, AP_STARTED, AP_STOPPED } event_kind_t;
typedef struct {
    event_kind_t kind;
    esp_netif_ip_info_t ip;
    char ssid[33];
} event_t;

// All credential changes and radio operations are serialized. Wi-Fi events
// enqueue only connection metadata, never credentials, into the worker.
static QueueHandle_t events;
static SemaphoreHandle_t lock;
static network_t known, candidate;
static portal_status_t view;
static bool linked, associated;
static enum { NORMAL, SWITCHING, TESTING, CONFIRMED } phase;
static uint64_t retry_at, expires_at, test_deadline, dns_at;
static const char *TAG = "setup";

static uint64_t ms(void) { return esp_timer_get_time() / 1000; }

static bool read_status(portal_status_t *out, TickType_t wait)
{
    if (!lock || xSemaphoreTake(lock, wait) != pdTRUE) return false;
    *out = view;
    xSemaphoreGive(lock);
    return true;
}

void portal_status(portal_status_t *out)
{
    if (!read_status(out, portMAX_DELAY)) *out = (portal_status_t){0};
}

bool portal_try_status(portal_status_t *out)
{
    // Keep sampling external sensors during a synchronous Wi-Fi scan.
    return read_status(out, 0);
}

bool portal_active(void)
{
    if (!lock) return false;
    xSemaphoreTake(lock, portMAX_DELAY);
    bool active = view.active;
    xSemaphoreGive(lock);
    return active;
}

static esp_err_t connect_to(const network_t *network)
{
    wifi_config_t sta = {0};
    memcpy(sta.sta.ssid, network->ssid, sizeof(sta.sta.ssid));
    memcpy(sta.sta.password, network->password, sizeof(sta.sta.password));
    sta.sta.threshold.authmode = network->password[0] ? WIFI_AUTH_WPA2_PSK : WIFI_AUTH_OPEN;
    sta.sta.sae_pwe_h2e = WPA3_SAE_PWE_BOTH;
    sta.sta.pmf_cfg.capable = true;
    sta.sta.pmf_cfg.required = false;
    esp_err_t err = esp_wifi_set_config(WIFI_IF_STA, &sta);
    return err == ESP_OK ? esp_wifi_connect() : err;
}

static esp_err_t open_locked(void)
{
    if (view.active) return ESP_OK;
    wifi_config_t ap = {0};
    ap.ap.ssid_len = strlen(view.ssid);
    memcpy(ap.ap.ssid, view.ssid, ap.ap.ssid_len);
    ap.ap.max_connection = 1;
    ap.ap.authmode = WIFI_AUTH_OPEN;
    ap.ap.channel = 1;
    esp_err_t err = esp_wifi_set_mode(WIFI_MODE_APSTA);
    if (err == ESP_OK) err = esp_wifi_set_config(WIFI_IF_AP, &ap);
    if (err != ESP_OK) {
        esp_wifi_set_mode(WIFI_MODE_STA);
        return err;
    }
    view.active = true;
    strlcpy(view.state, "ready", sizeof(view.state));
    view.ip[0] = 0;
    expires_at = known.ssid[0] ? ms() + 300000 : 0;
    ESP_LOGI(TAG, "Setup network %s at http://192.168.4.1/", view.ssid);
    return ESP_OK;
}

esp_err_t portal_open(void)
{
    xSemaphoreTake(lock, portMAX_DELAY);
    esp_err_t err = open_locked();
    xSemaphoreGive(lock);
    return err;
}

static void discard_candidate(void)
{
    phase = NORMAL;
    memset(&candidate, 0, sizeof(candidate));
    esp_wifi_disconnect();
    associated = linked = false;
    radar_network_down();
    retry_at = known.ssid[0] ? ms() + 700 : 0;
    strlcpy(view.state, "failed", sizeof(view.state));
    view.ip[0] = 0;
}

static esp_err_t close_locked(void)
{
    if (!view.active) return ESP_OK;
    if (!known.ssid[0]) return ESP_ERR_INVALID_STATE;
    if (phase == SWITCHING || phase == TESTING) discard_candidate();
    portal_dns_stop();
    esp_err_t err = esp_wifi_set_mode(WIFI_MODE_STA);
    if (err != ESP_OK) {
        portal_dns_start();
        expires_at = ms() + 1000;
        return err;
    }
    view.active = false;
    dns_at = 0;
    expires_at = 0;
    phase = NORMAL;
    if (!linked) retry_at = ms() + 700;
    ESP_LOGI(TAG, "Setup access point closed");
    return ESP_OK;
}

esp_err_t portal_close(void)
{
    xSemaphoreTake(lock, portMAX_DELAY);
    esp_err_t err = close_locked();
    xSemaphoreGive(lock);
    return err;
}

esp_err_t portal_join(const char *ssid, const char *password)
{
    if (!ssid || !password || !ssid[0] || strlen(ssid) > 32 || strlen(password) > 63 ||
        (password[0] && strlen(password) < 8)) return ESP_ERR_INVALID_ARG;
    xSemaphoreTake(lock, portMAX_DELAY);
    esp_err_t err = ESP_ERR_INVALID_STATE;
    if (view.active && phase == NORMAL) {
        strlcpy(candidate.ssid, ssid, sizeof(candidate.ssid));
        strlcpy(candidate.password, password, sizeof(candidate.password));
        strlcpy(view.state, "connecting", sizeof(view.state));
        view.ip[0] = 0;
        phase = SWITCHING;
        associated = linked = false;
        radar_network_down();
        esp_wifi_disconnect();
        // Drain the old station's events before attempting the new association.
        retry_at = ms() + 500;
        test_deadline = ms() + 20000;
        err = ESP_OK;
    }
    xSemaphoreGive(lock);
    return err;
}

esp_err_t portal_scan(wifi_ap_record_t *records, uint16_t *count)
{
    wifi_scan_config_t cfg = {
        .scan_type = WIFI_SCAN_TYPE_ACTIVE, .scan_time.active = {.min = 20, .max = 80},
    };
    xSemaphoreTake(lock, portMAX_DELAY);
    esp_err_t err = ESP_ERR_INVALID_STATE;
    if (view.active && phase == NORMAL) {
        err = esp_wifi_scan_start(&cfg, true);
        if (err == ESP_OK) {
            err = esp_wifi_scan_get_ap_records(count, records);
            if (err != ESP_OK) esp_wifi_clear_ap_list();
        }
    }
    xSemaphoreGive(lock);
    return err;
}

static void on_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    event_t event = {0};
    if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        event.kind = STA_GOT_IP;
        event.ip = ((ip_event_got_ip_t *)data)->ip_info;
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_CONNECTED) {
        wifi_event_sta_connected_t *sta = data;
        event.kind = STA_JOINED;
        memcpy(event.ssid, sta->ssid, sta->ssid_len > 32 ? 32 : sta->ssid_len);
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        event.kind = STA_DOWN;
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_AP_START) {
        event.kind = AP_STARTED;
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_AP_STOP) {
        event.kind = AP_STOPPED;
    } else return;
    xQueueSend(events, &event, 0);
}

static void handle_event(const event_t *event)
{
    if (event->kind == AP_STARTED) {
        // Applying the SSID just after enabling AP+STA can restart the AP.
        // Let the interface settle before binding DNS to its lwIP index.
        if (view.active) dns_at = ms() + 100;
    } else if (event->kind == AP_STOPPED) {
        dns_at = 0;
        if (view.active) portal_dns_stop();
    } else if (event->kind == STA_DOWN) {
        linked = associated = false;
        radar_network_down();
        if (phase == TESTING) discard_candidate();
        else if (phase != SWITCHING && known.ssid[0] && !view.active) retry_at = ms() + 3000;
    } else if (event->kind == STA_JOINED) {
        const network_t *expected = phase == TESTING ? &candidate : &known;
        associated = phase != SWITCHING && !strcmp(event->ssid, expected->ssid);
    } else if (event->kind == STA_GOT_IP && associated && event->ip.ip.addr) {
        wifi_ap_record_t ap;
        if (esp_wifi_sta_get_ap_info(&ap) != ESP_OK) return;
        if (phase == TESTING) {
            if (strcmp((char *)ap.ssid, candidate.ssid) ||
                !radar_store_credentials(candidate.ssid, candidate.password)) {
                discard_candidate();
                return;
            }
            known = candidate;
            memset(&candidate, 0, sizeof(candidate));
            phase = CONFIRMED;
            strlcpy(view.state, "connected", sizeof(view.state));
            snprintf(view.ip, sizeof(view.ip), IPSTR, IP2STR(&event->ip.ip));
            expires_at = ms() + 12000;
        }
        linked = true;
        retry_at = 0;
        radar_network_up(&ap, &event->ip);
    }
}

static void worker(void *arg)
{
    uint64_t pressed_at = 0;
    bool triggered = false;
    for (;;) {
        event_t event;
        bool have = xQueueReceive(events, &event, pdMS_TO_TICKS(100)) == pdTRUE;
        xSemaphoreTake(lock, portMAX_DELAY);
        if (have) handle_event(&event);
        uint64_t now = ms();
        if (gpio_get_level(RADAR_BOOT_PIN)) {
            pressed_at = 0;
            triggered = false;
        } else if (!pressed_at) pressed_at = now;
        else if (!triggered && now - pressed_at >= 4000) {
            open_locked();
            triggered = true;
        }
        if (expires_at && now >= expires_at) close_locked();
        if (dns_at && now >= dns_at) {
            dns_at = 0;
            if (view.active) portal_dns_start();
        }
        if ((phase == SWITCHING || phase == TESTING) && now >= test_deadline) {
            discard_candidate();
        } else if (retry_at && now >= retry_at) {
            retry_at = 0;
            if (phase == SWITCHING) {
                phase = TESTING;
                if (connect_to(&candidate) != ESP_OK) discard_candidate();
            } else if (phase == NORMAL && known.ssid[0] && !linked) {
                if (connect_to(&known) != ESP_OK && !view.active) retry_at = now + 3000;
            }
        }
        xSemaphoreGive(lock);
    }
}

void portal_init(void)
{
    lock = xSemaphoreCreateMutex();
    events = xQueueCreate(12, sizeof(event_t));
    ESP_ERROR_CHECK(lock && events ? ESP_OK : ESP_ERR_NO_MEM);
    gpio_config_t boot = {
        .pin_bit_mask = 1ULL << RADAR_BOOT_PIN, .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE, .intr_type = GPIO_INTR_DISABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&boot));
    uint8_t mac[6];
    ESP_ERROR_CHECK(esp_read_mac(mac, ESP_MAC_WIFI_STA));
    snprintf(view.ssid, sizeof(view.ssid), "Lolisoft Radar-%02X%02X", mac[4], mac[5]);

    // The default AP netif has 192.168.4.1/24. Announce our own resolver only on
    // that interface, before the DHCP server starts. No forwarding or NAT.
    esp_netif_t *ap = esp_netif_get_handle_from_ifkey("WIFI_AP_DEF");
    esp_netif_dns_info_t dns = {.ip = ESP_IP4ADDR_INIT(192, 168, 4, 1)};
    uint8_t offer_dns = 1;
    ESP_ERROR_CHECK(esp_netif_set_dns_info(ap, ESP_NETIF_DNS_MAIN, &dns));
    ESP_ERROR_CHECK(esp_netif_dhcps_option(ap, ESP_NETIF_OP_SET, ESP_NETIF_DOMAIN_NAME_SERVER,
                                          &offer_dns, sizeof(offer_dns)));
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, on_event, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_event, NULL));
    if (radar_credentials(known.ssid, known.password)) retry_at = ms() + 50;
    else ESP_ERROR_CHECK(portal_open());
    ESP_ERROR_CHECK(xTaskCreate(worker, "radar_network", 6144, NULL, 4, NULL)
                    == pdPASS ? ESP_OK : ESP_ERR_NO_MEM);
}
