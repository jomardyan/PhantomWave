#include "portal_dns.h"

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "esp_log.h"
#include "esp_netif.h"
#include "lwip/netif.h"
#include "lwip/tcpip.h"
#include "lwip/udp.h"

// All PCB operations, including shutdown, run on the lwIP thread. No idle
// worker or open sockets are left behind when the temporary AP closes.
static struct udp_pcb *server;
enum { MAX_QUESTION = 12 + 255 + 4, ANSWER_BYTES = 16 };

// Transform one uncompressed IN question in place, discarding any EDNS extras.
// The caller reserves MAX_QUESTION + ANSWER_BYTES bytes for this buffer.
static size_t dns_reply(uint8_t *q, size_t n)
{
    if (n < 17 || n > MAX_QUESTION || (q[2] & 0xfe) || (q[3] & 0xcf) ||
        q[4] || q[5] != 1 || q[6] || q[7] || q[8] || q[9]) return 0;
    size_t i = 12;
    while (i < n && q[i]) {
        size_t len = q[i++];
        if (len > 63 || len > n - i) return 0;
        i += len;
    }
    if (i + 5 > n || q[i + 3] || q[i + 4] != 1) return 0;
    bool ipv4 = q[i + 1] == 0 && q[i + 2] == 1;
    i += 5;

    q[2] = 0x84 | (q[2] & 1);  // Answer, authoritative, preserve recursion request.
    q[3] = q[10] = q[11] = 0;
    if (!ipv4) return i;  // AAAA and other types get NOERROR with no data.

    static const uint8_t answer[ANSWER_BYTES] = {
        0xc0, 0x0c, 0, 1, 0, 1, 0, 0, 0, 5, 0, 4, 192, 168, 4, 1
    };
    q[7] = 1;
    memcpy(q + i, answer, sizeof(answer));
    return i + sizeof(answer);
}

static void receive_query(void *arg, struct udp_pcb *pcb, struct pbuf *in,
                          const ip_addr_t *source, u16_t port)
{
    // The PCB accepts IPv4 on the SoftAP only. Do not reply to a broadcast,
    // the AP itself, or a request with an off-subnet return address.
    uint32_t peer = lwip_ntohl(ip4_addr_get_u32(ip_2_ip4(source)));
    if (port && peer >= 0xc0a80402u && peer <= 0xc0a804feu && in->tot_len >= 17) {
        struct pbuf *out = pbuf_alloc(PBUF_TRANSPORT, MAX_QUESTION + ANSWER_BYTES, PBUF_RAM);
        if (out) {
            size_t n = pbuf_copy_partial(in, out->payload, MAX_QUESTION, 0);
            size_t length = dns_reply(out->payload, n);
            if (length) {
                pbuf_realloc(out, (u16_t)length);
                udp_sendto(pcb, out, source, port);
            }
            pbuf_free(out);
        }
    }
    pbuf_free(in);
}

typedef struct {
    int index;
    bool running;
} start_request_t;

static void start_on_lwip(void *arg)
{
    start_request_t *request = arg;
    if (!server) {
        struct netif *ap = netif_get_by_index((u8_t)request->index);
        if (!ap) return;
        ip_addr_t addr;
        IP_ADDR4(&addr, 192, 168, 4, 1);
        server = udp_new_ip_type(IPADDR_TYPE_V4);
        if (!server) return;
        udp_bind_netif(server, ap);
        if (udp_bind(server, &addr, 53) != ERR_OK) {
            udp_remove(server);
            server = NULL;
            return;
        }
        udp_recv(server, receive_query, NULL);
    }
    request->running = true;
}

static void stop_on_lwip(void *arg)
{
    if (server) udp_remove(server);
    server = NULL;
}

void portal_dns_start(void)
{
    esp_netif_t *ap = esp_netif_get_handle_from_ifkey("WIFI_AP_DEF");
    start_request_t request = {.index = ap ? esp_netif_get_netif_impl_index(ap) : -1};
    if (request.index <= 0 || tcpip_callback_wait(start_on_lwip, &request) != ERR_OK ||
        !request.running) {
        ESP_LOGW("portal_dns", "Captive DNS unavailable. Open http://192.168.4.1/ directly.");
    } else {
        ESP_LOGI("portal_dns", "Setup DNS ready on AP interface %d", request.index);
    }
}

void portal_dns_stop(void)
{
    if (tcpip_callback_wait(stop_on_lwip, NULL) != ERR_OK) {
        ESP_LOGW("portal_dns", "Could not schedule DNS shutdown");
    }
}
