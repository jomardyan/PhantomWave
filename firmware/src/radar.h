#pragma once

#include "detector.h"
#include "pattern.h"
#include "activity_log.h"
#include "esp_err.h"
#include "esp_wifi_types.h"
#include "esp_netif.h"

#define RADAR_HOST "radar"
#define RADAR_TRACE_SIZE 120

typedef struct {
    uint64_t at;
    int8_t activity, rssi;
    uint8_t pps, bands[DETECTOR_BANDS];
} trace_point_t;

typedef struct {
    uint64_t uptime;
    detector_reading_t reading;
    const char *state;
    int8_t rssi;
    uint8_t sensitivity, hold, channel;
    char ip[16];
    uint32_t session;
    activity_log_t log;
    pattern_status_t training;
    uint16_t prep_ms;
    bool mismatch, saving;
    uint32_t skipped, accepted;
} radar_status_t;

void radar_snapshot(radar_status_t *out);
unsigned radar_trace(trace_point_t *out, uint32_t *session);
esp_err_t radar_train(const char *action);
esp_err_t radar_save_settings(uint8_t sensitivity, uint8_t hold);
void radar_calibrate(void);
void radar_http_start(void);
void radar_network_up(const wifi_ap_record_t *ap, const esp_netif_ip_info_t *ip);
void radar_network_down(void);
