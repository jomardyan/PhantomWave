#pragma once

#include "esp_http_server.h"
#include "esp_netif.h"
#include "esp_wifi.h"

typedef struct {
    bool active;
    char ssid[33], ip[16], state[16];
} portal_status_t;

void portal_init(void);
bool portal_active(void);
void portal_status(portal_status_t *out);
bool portal_try_status(portal_status_t *out);
esp_err_t portal_open(void);
esp_err_t portal_close(void);
esp_err_t portal_join(const char *ssid, const char *password);
esp_err_t portal_scan(wifi_ap_record_t *records, uint16_t *count);

bool radar_same_origin(httpd_req_t *req);
bool portal_request(httpd_req_t *req);
esp_err_t portal_status_get(httpd_req_t *req);
esp_err_t portal_scan_get(httpd_req_t *req);
esp_err_t portal_wifi_post(httpd_req_t *req);
esp_err_t portal_start_post(httpd_req_t *req);
esp_err_t portal_stop_post(httpd_req_t *req);
esp_err_t portal_not_found(httpd_req_t *req, httpd_err_code_t err);
