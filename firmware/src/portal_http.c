// HTTP setup is confined to the ESP32's own access point. Only the two
// commands that open and close it are accepted over the existing LAN.
#include "portal.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "cJSON.h"
#include "esp_netif.h"
#include "lwip/inet.h"
#include "lwip/sockets.h"

#define AP_ADDRESS 0xc0a80401u   // 192.168.4.1 in host byte order
#define SCAN_LIMIT 16
#define BODY_LIMIT 640u

// ESP-IDF's HTTP server uses a dual-stack socket when IPv6 is enabled.
static uint32_t endpoint(httpd_req_t *req, bool remote)
{
    int fd = httpd_req_to_sockfd(req);
    struct sockaddr_storage storage = {0};
    struct sockaddr *addr = (struct sockaddr *)&storage;
    socklen_t len = sizeof(storage);
    if (fd < 0 || (remote ? getpeername(fd, addr, &len) : getsockname(fd, addr, &len)))
        return 0;
    if (addr->sa_family == AF_INET && len >= sizeof(struct sockaddr_in))
        return ntohl(((struct sockaddr_in *)addr)->sin_addr.s_addr);
#if LWIP_IPV6
    if (addr->sa_family == AF_INET6 && len >= sizeof(struct sockaddr_in6)) {
        const struct in6_addr *ip = &((struct sockaddr_in6 *)addr)->sin6_addr;
        if (IN6_IS_ADDR_V4MAPPED(ip)) {
            uint32_t v4;
            memcpy(&v4, ip->s6_addr + 12, sizeof(v4));
            return ntohl(v4);
        }
    }
#endif
    return 0;
}

bool portal_request(httpd_req_t *req)
{
    if (!portal_active() || endpoint(req, false) != AP_ADDRESS) return false;
    uint32_t peer = endpoint(req, true);
    return peer > AP_ADDRESS && peer < (AP_ADDRESS | 0xffu);
}

static bool station_request(httpd_req_t *req)
{
    esp_netif_t *sta = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
    esp_netif_ip_info_t info;
    uint32_t local = endpoint(req, false);
    return local && local != AP_ADDRESS && sta && esp_netif_is_netif_up(sta) &&
           esp_netif_get_ip_info(sta, &info) == ESP_OK && local == ntohl(info.ip.addr);
}

static esp_err_t reply(httpd_req_t *req, const char *status, const char *json)
{
    httpd_resp_set_status(req, status);
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    httpd_resp_set_hdr(req, "X-Content-Type-Options", "nosniff");
    return httpd_resp_sendstr(req, json);
}

static esp_err_t send_object(httpd_req_t *req, cJSON *root)
{
    char *text = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    if (!text) return httpd_resp_send_500(req);
    esp_err_t result = reply(req, "200 OK", text);
    cJSON_free(text);
    return result;
}

static esp_err_t setup_info(httpd_req_t *req, bool started)
{
    portal_status_t status = {0};
    portal_status(&status);
    cJSON *root = cJSON_CreateObject();
    if (!root || !cJSON_AddStringToObject(root, "ssid", status.ssid) ||
        !cJSON_AddBoolToObject(root, "active", status.active) ||
        !cJSON_AddStringToObject(root, "state", status.state) ||
        !cJSON_AddStringToObject(root, "ip", status.ip) ||
        (started && !cJSON_AddBoolToObject(root, "ok", true))) {
        cJSON_Delete(root);
        return httpd_resp_send_500(req);
    }
    return send_object(req, root);
}

esp_err_t portal_status_get(httpd_req_t *req)
{
    if (!portal_request(req)) return httpd_resp_send_404(req);
    return setup_info(req, false);
}

// SSIDs are arbitrary bytes. A browser cannot round-trip invalid UTF-8 through
// a JSON string. Skip these records rather than corrupting the entire scan.
static bool valid_utf8(const unsigned char *s)
{
    while (*s) {
        unsigned lead = *s++;
        if (lead < 0x80) continue;
        if (lead < 0xc2 || lead > 0xf4) return false;
        if ((lead == 0xe0 && *s < 0xa0) || (lead == 0xed && *s >= 0xa0) ||
            (lead == 0xf0 && *s < 0x90) || (lead == 0xf4 && *s >= 0x90)) return false;
        unsigned n = lead < 0xe0 ? 1 : lead < 0xf0 ? 2 : 3;
        while (n--) if ((*s++ & 0xc0) != 0x80) return false;
    }
    return true;
}

static bool supported(wifi_auth_mode_t mode)
{
    return mode == WIFI_AUTH_OPEN || mode == WIFI_AUTH_WPA2_PSK ||
           mode == WIFI_AUTH_WPA_WPA2_PSK || mode == WIFI_AUTH_WPA3_PSK ||
           mode == WIFI_AUTH_WPA2_WPA3_PSK;
}

esp_err_t portal_scan_get(httpd_req_t *req)
{
    if (!portal_request(req)) return httpd_resp_send_404(req);
    uint16_t count = SCAN_LIMIT;
    wifi_ap_record_t *records = calloc(count, sizeof(*records));
    if (!records) return httpd_resp_send_500(req);
    if (portal_scan(records, &count) != ESP_OK || count > SCAN_LIMIT) {
        free(records);
        return reply(req, "503 Service Unavailable", "{\"error\":\"Scan unavailable\"}");
    }
    cJSON *root = cJSON_CreateObject();
    cJSON *list = root ? cJSON_AddArrayToObject(root, "networks") : NULL;
    if (!list) goto no_memory;
    for (unsigned i = 0; i < count; ++i) {
        wifi_ap_record_t *ap = &records[i];
        ap->ssid[sizeof(ap->ssid) - 1] = 0;
        if (!ap->ssid[0] || !supported(ap->authmode) || !valid_utf8(ap->ssid)) continue;
        const char *name = (const char *)ap->ssid;
        bool duplicate = false;
        for (unsigned j = 0; j < i; ++j) {
            if (supported(records[j].authmode) && !strcmp((const char *)records[j].ssid, name)) {
                duplicate = true;
                break;
            }
        }
        if (duplicate) continue;
        cJSON *item = cJSON_CreateObject();
        if (!item || !cJSON_AddItemToArray(list, item)) {
            cJSON_Delete(item);
            goto no_memory;
        }
        if (!cJSON_AddStringToObject(item, "ssid", name) ||
            !cJSON_AddNumberToObject(item, "rssi", ap->rssi) ||
            !cJSON_AddBoolToObject(item, "secure", ap->authmode != WIFI_AUTH_OPEN))
            goto no_memory;
    }
    free(records);
    return send_object(req, root);

no_memory:
    free(records);
    cJSON_Delete(root);
    return httpd_resp_send_500(req);
}

// Reject nested containers before cJSON recursion on the small HTTP task
// stack. Quoted punctuation is legal in SSIDs and passwords. Reject escaped
// NULs so a parsed C string cannot silently lose part of a credential.
static bool flat_body(const char *text, size_t size)
{
    bool quoted = false, object = false;
    for (size_t i = 0; i < size; ++i) {
        unsigned char ch = text[i];
        if (!ch) return false;
        if (ch == '"') quoted = !quoted;
        else if (!quoted) {
            if (ch == '[' || (ch == '{' && object)) return false;
            if (ch == '{') object = true;
            if (ch < 32 && ch != '\t' && ch != '\n' && ch != '\r') return false;
        } else if (ch < 32) return false;
        else if (ch == '\\') {
            if (++i >= size) return false;
            if (text[i] != 'u') continue;
            if (size - i <= 4 || !memcmp(text + i + 1, "0000", 4)) return false;
            for (int j = 0; j < 4; ++j) {
                ++i;
                if (!isxdigit((unsigned char)text[i])) return false;
            }
        }
    }
    return object && !quoted;
}

static void wipe(void *ptr, size_t length)
{
    volatile unsigned char *p = ptr;
    while (length--) *p++ = 0;
}

typedef enum { JOIN_NETWORK, OPEN_SETUP, CLOSE_SETUP } action_t;

static esp_err_t handle_post(httpd_req_t *req, action_t action)
{
    bool allowed = action == JOIN_NETWORK ? portal_request(req) : station_request(req);
    if (!allowed || !radar_same_origin(req)) {
        reply(req, "403 Forbidden", "{\"error\":\"Use the device address on the correct network\"}");
        return ESP_FAIL; // Close the socket with the unread body.
    }
    char type[64];
    if (httpd_req_get_hdr_value_str(req, "Content-Type", type, sizeof(type)) != ESP_OK ||
        strncasecmp(type, "application/json", 16) || (type[16] && type[16] != ';') ||
        req->content_len < 2 || req->content_len > BODY_LIMIT) {
        reply(req, "400 Bad Request", "{\"error\":\"Expected a small JSON object\"}");
        return ESP_FAIL;
    }
    char *body = malloc(req->content_len + 1);
    if (!body) {
        httpd_resp_send_500(req);
        return ESP_FAIL;
    }
    size_t used = 0;
    while (used < req->content_len) {
        int n = httpd_req_recv(req, body + used, req->content_len - used);
        if (n <= 0) {
            wipe(body, used);
            free(body);
            return ESP_FAIL;
        }
        used += n;
    }
    body[used] = 0;
    cJSON *root = flat_body(body, used) ? cJSON_ParseWithOpts(body, NULL, true) : NULL;
    wipe(body, used);
    free(body);
    bool valid = cJSON_IsObject(root);
    esp_err_t result = ESP_FAIL;
    if (action == JOIN_NETWORK) {
        const char *ssid = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "ssid"));
        const char *key = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root, "password"));
        valid = valid && cJSON_GetArraySize(root) == 2 && ssid && key &&
                *ssid && strlen(ssid) <= 32 && (!*key || (strlen(key) >= 8 && strlen(key) <= 63)) &&
                valid_utf8((const unsigned char *)ssid) && valid_utf8((const unsigned char *)key);
        if (valid) result = portal_join(ssid, key);
    } else {
        valid = valid && !root->child;
        if (valid) result = action == OPEN_SETUP ? portal_open() : portal_close();
    }
    cJSON *child;
    cJSON_ArrayForEach(child, root) {
        if (child->valuestring) wipe(child->valuestring, strlen(child->valuestring));
    }
    cJSON_Delete(root);
    if (!valid) return reply(req, "400 Bad Request", "{\"error\":\"Invalid setup details\"}");
    if (result != ESP_OK) return reply(req, "409 Conflict", "{\"error\":\"Setup unavailable or busy\"}");
    if (action == OPEN_SETUP) return setup_info(req, true);
    return reply(req, "200 OK", "{\"ok\":true}");
}

esp_err_t portal_wifi_post(httpd_req_t *req)  { return handle_post(req, JOIN_NETWORK); }
esp_err_t portal_start_post(httpd_req_t *req) { return handle_post(req, OPEN_SETUP); }
esp_err_t portal_stop_post(httpd_req_t *req)  { return handle_post(req, CLOSE_SETUP); }

esp_err_t portal_not_found(httpd_req_t *req, httpd_err_code_t err)
{
    if (err == HTTPD_404_NOT_FOUND && req->method == HTTP_GET && portal_request(req)) {
        httpd_resp_set_status(req, "302 Found");
        httpd_resp_set_hdr(req, "Location", "http://192.168.4.1/");
        httpd_resp_set_hdr(req, "Cache-Control", "no-store");
        return httpd_resp_send(req, NULL, 0);
    }
    return httpd_resp_send_404(req);
}
