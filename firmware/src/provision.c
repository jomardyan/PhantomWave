// Shared credential storage and the USB setup fallback. Never log the credentials.
#include "provision.h"
#ifdef RADAR_HOMEKIT
#include "radar_homekit.h"
#endif
#include <stdio.h>
#include <string.h>
#include "driver/uart.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs.h"

#if __has_include("secrets.h")
#include "secrets.h"
#endif
#ifndef RADAR_WIFI_SSID
#define RADAR_WIFI_SSID ""
#endif
#ifndef RADAR_WIFI_PASSWORD
#define RADAR_WIFI_PASSWORD ""
#endif

typedef struct {
    char name[33];
    char key[65];
} network_t;
static network_t active;

bool radar_store_credentials(const char *ssid, const char *password)
{
    if (!ssid || !password || !ssid[0] || strlen(ssid) > 32 ||
        (password[0] && strlen(password) < 8) || strlen(password) > 63) return false;
    network_t next = {0};
    strlcpy(next.name, ssid, sizeof(next.name));
    strlcpy(next.key, password, sizeof(next.key));
    nvs_handle_t config;
    esp_err_t err = nvs_open("radar_setup", NVS_READWRITE, &config);
    if (err == ESP_OK) {
        err = nvs_set_blob(config, "network", &next, sizeof(next));
        if (err == ESP_OK) err = nvs_commit(config);
        nvs_close(config);
    }
    return err == ESP_OK;
}

bool radar_credentials(char ssid[33], char password[65])
{
    memcpy(ssid, active.name, sizeof(active.name));
    memcpy(password, active.key, sizeof(active.key));
    return active.name[0] != 0;
}

static int digit(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return 10 + c - 'a';
    if (c >= 'A' && c <= 'F') return 10 + c - 'A';
    return -1;
}

static bool decode(const char *text, char *out, size_t capacity)
{
    size_t n = strlen(text);
    if (n % 2 || n / 2 >= capacity) return false;
    for (size_t i = 0; i < n; i += 2) {
        int hi = digit(text[i]), lo = digit(text[i+1]);
        if (hi < 0 || lo < 0 || (hi == 0 && lo == 0)) return false;
        out[i / 2] = (char)((hi << 4) | lo);
    }
    out[n / 2] = 0;
    return true;
}

static void report_status(void)
{
    esp_netif_t *net = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
    esp_netif_ip_info_t info = {0};
    if (net && esp_netif_is_netif_up(net) && esp_netif_get_ip_info(net, &info) == ESP_OK && info.ip.addr) {
        printf("RADAR_READY http://" IPSTR "/\n", IP2STR(&info.ip));
    } else {
        puts(active.name[0] ? "RADAR_CONNECTING" : "RADAR_WAITING");
    }
    fflush(stdout);
}

static void on_ip(void *arg, esp_event_base_t base, int32_t event_id, void *data)
{
    report_status();
}

static void command(char *line)
{
#ifdef RADAR_HOMEKIT
    if (!strcmp(line, "RADAR_HOME_RESET CONFIRM")) {
        puts(radar_homekit_reset_pairings() ? "RADAR_HOME_RESETTING" : "RADAR_HOME_NOT_PAIRED");
        fflush(stdout);
        return;
    }
#endif
    if (!strcmp(line, "RADAR_STATUS")) {
        report_status();
        return;
    }
    if (strncmp(line, "RADAR_SET ", 10)) return;
    char *ssid = line + 10;
    char *key = strchr(ssid, ' ');
    network_t next = {0};
    if (!key) { puts("RADAR_INVALID"); return; }
    *key++ = 0;
    if (!decode(ssid, next.name, sizeof(next.name)) || !next.name[0] ||
        !decode(key, next.key, sizeof(next.key)) || strlen(next.key) < 8 || strlen(next.key) > 63) {
        puts("RADAR_INVALID");
        return;
    }
    if (!radar_store_credentials(next.name, next.key)) { puts("RADAR_WRITE_ERROR"); return; }
    puts("RADAR_SAVED");
    fflush(stdout);
    vTaskDelay(pdMS_TO_TICKS(250));
    esp_restart();
}

static void serial_task(void *arg)
{
    char line[220];
    size_t pos = 0;
    for (;;) {
        uint8_t bytes[64];
        // A short command can be smaller than the buffer. Do not wait for 64 bytes.
        int count = uart_read_bytes(UART_NUM_0, bytes, sizeof(bytes), pdMS_TO_TICKS(40));
        for (int i = 0; i < count; ++i) {
            if (bytes[i] == '\r' || bytes[i] == '\n') {
                if (pos && pos < sizeof(line)) { line[pos] = 0; command(line); }
                pos = 0;
            } else if (pos < sizeof(line)) {
                line[pos++] = (char)bytes[i];
            }
        }
    }
}

void radar_provision_init(void)
{
    nvs_handle_t h;
    size_t size = sizeof(active);
    bool loaded = false;
    if (nvs_open("radar_setup", NVS_READONLY, &h) == ESP_OK) {
        loaded = nvs_get_blob(h, "network", &active, &size) == ESP_OK &&
                 size == sizeof(active) && active.name[0] && !active.name[32] && !active.key[64];
        nvs_close(h);
    }
    if (!loaded) {
        strlcpy(active.name, RADAR_WIFI_SSID, sizeof(active.name));
        strlcpy(active.key, RADAR_WIFI_PASSWORD, sizeof(active.key));
    }
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_ip, NULL));
    ESP_ERROR_CHECK(uart_driver_install(UART_NUM_0, 1024, 0, 0, NULL, 0));
    if (xTaskCreate(serial_task, "radar_usb", 4096, NULL, 3, NULL) != pdPASS) {
        ESP_ERROR_CHECK(ESP_ERR_NO_MEM);
    }
    report_status();
}
