#include <stdio.h>
#include <string.h>
#include <stdatomic.h>
#include "driver/uart.h"
#include "esp_event.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "nvs_flash.h"
#include "ping/ping_sock.h"
#include "lwip/sockets.h"
#include "motion.h"

typedef struct {
    uint64_t ms;
    uint8_t mac[6];
    int8_t rssi, iq[128];
} frame_t;

static QueueHandle_t frames, links;
static atomic_uint drops;
static unsigned seq, node;
static esp_ip4_addr_t local_ip;
static unsigned probes;

static uint64_t now(void) { return esp_timer_get_time() / 1000; }

static void emit(const char *state, const motion_t *m, int rssi, uint64_t ms) {
    printf("{\"v\":1,\"node\":\"%06x\",\"sensor\":\"csi\",\"seq\":%u,"
           "\"ms\":%llu,\"state\":\"%s\",\"drops\":%u",
           node, seq++, (unsigned long long)ms, state, atomic_load(&drops));
    if (local_ip.addr)
        printf(",\"ip\":\"" IPSTR "\",\"udp\":%u", IP2STR(&local_ip), probes);
    if (m) {
        printf(",\"rssi\":%d,\"score\":%.4f,\"threshold\":%.4f,\"bands\":[",
               rssi, m->score, m->threshold);
        for (int i = 0; i < 8; i++) printf("%s%.4f", i ? "," : "", m->bands[i]);
        printf("]");
    }
    puts("}");
    fflush(stdout);
}

static void status(const char *state) { emit(state, NULL, 0, now()); }

// Binary USB command: 'W', SSID byte count, password byte count, then both strings.
static void provision(void) {
    wifi_config_t cfg = {0};
    for (;;) {
        status("setup");
        uint8_t h[3];
        if (uart_read_bytes(0, h, 3, pdMS_TO_TICKS(1000)) != 3 ||
            h[0] != 'W' || !h[1] || h[1] > 32 || h[2] < 8 || h[2] > 63 ||
            uart_read_bytes(0, cfg.sta.ssid, h[1], pdMS_TO_TICKS(500)) != h[1] ||
            uart_read_bytes(0, cfg.sta.password, h[2], pdMS_TO_TICKS(500)) != h[2]) {
            memset(&cfg, 0, sizeof cfg);
            uart_flush_input(0);
            continue;
        }
        cfg.sta.threshold.authmode = WIFI_AUTH_WPA2_PSK;
        ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &cfg));
        return;
    }
}

static void radio(void *ctx, wifi_csi_info_t *info) {
    if (!info || !info->buf || info->len < 128 || info->rx_ctrl.rx_state) return;
    frame_t f = {.ms = now(), .rssi = info->rx_ctrl.rssi};
    memcpy(f.mac, info->mac, 6);
    memcpy(f.iq, info->buf, sizeof f.iq);
    if (!xQueueSend(frames, &f, 0)) atomic_fetch_add(&drops, 1);
}

static void link_event(void *ctx, esp_event_base_t base, int32_t id, void *data) {
    uint32_t gw = base == IP_EVENT ? ((ip_event_got_ip_t *)data)->ip_info.gw.addr : 0;
    xQueueOverwrite(links, &gw);
}

static esp_ping_handle_t probe(uint32_t gw) {
    esp_ping_config_t cfg = ESP_PING_DEFAULT_CONFIG();
    ip_addr_set_ip4_u32(&cfg.target_addr, gw);
    cfg.interval_ms = 50;
    cfg.timeout_ms = 40;
    cfg.count = ESP_PING_COUNT_INFINITE;
    esp_ping_callbacks_t callbacks = {0};
    esp_ping_handle_t handle;
    ESP_ERROR_CHECK(esp_ping_new_session(&cfg, &callbacks, &handle));
    ESP_ERROR_CHECK(esp_ping_start(handle));
    return handle;
}

void app_main(void) {
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);
    ESP_ERROR_CHECK(uart_driver_install(0, 1024, 0, 0, NULL, 0));
    frames = xQueueCreate(16, sizeof(frame_t));
    links = xQueueCreate(1, sizeof(uint32_t));
    assert(frames && links);
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_t *sta = esp_netif_create_default_wifi_sta();
    wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&init));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    uint8_t mac[6];
    ESP_ERROR_CHECK(esp_wifi_get_mac(WIFI_IF_STA, mac));
    node = mac[3] << 16 | mac[4] << 8 | mac[5];
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, WIFI_EVENT_STA_DISCONNECTED, link_event, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, link_event, NULL));
    provision();
    ESP_ERROR_CHECK(esp_wifi_start());
    ESP_ERROR_CHECK(esp_wifi_set_ps(WIFI_PS_NONE));
    ESP_ERROR_CHECK(esp_wifi_set_bandwidth(WIFI_IF_STA, WIFI_BW_HT20));
    wifi_csi_config_t csi = {.lltf_en = true, .channel_filter_en = true};
    ESP_ERROR_CHECK(esp_wifi_set_csi_config(&csi));
    ESP_ERROR_CHECK(esp_wifi_set_csi_rx_cb(radio, NULL));
    status("connecting");
    ESP_ERROR_CHECK(esp_wifi_connect());

    int fd = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    struct sockaddr_in addr = {.sin_family = AF_INET, .sin_port = htons(49320)};
    if (fd < 0 || bind(fd, (struct sockaddr *)&addr, sizeof addr) != 0) {
        status("udp_error");
        return;
    }
    uint32_t gw;
    esp_ping_handle_t ping = NULL;
    wifi_ap_record_t ap = {0};
    motion_t m = {0};
    uint64_t report = 0;
    for (;;) {
        if (xQueueReceive(links, &gw, ping ? 0 : pdMS_TO_TICKS(1000))) {
            local_ip.addr = 0;
            probes = 0;
            if (ping) {
                ESP_ERROR_CHECK(esp_wifi_set_csi(false));
                esp_ping_stop(ping);
                esp_ping_delete_session(ping);
                ping = NULL;
            }
            if (!gw || esp_wifi_sta_get_ap_info(&ap) != ESP_OK) {
                status("reconnecting");
                vTaskDelay(pdMS_TO_TICKS(1500));
                esp_wifi_connect();
                continue;
            }
            m = (motion_t){0};
            esp_netif_ip_info_t net;
            ESP_ERROR_CHECK(esp_netif_get_ip_info(sta, &net));
            local_ip = net.ip;
            xQueueReset(frames);
            ESP_ERROR_CHECK(esp_wifi_set_csi(true));
            ping = probe(gw);
            status("connected");
            report = now();
        }
        if (!ping) continue;
        char packet[8];
        for (int i = 0; i < 8; i++) {
            int n = recv(fd, packet, sizeof packet, MSG_DONTWAIT);
            if (n < 0) break;
            if (n == 4 && !memcmp(packet, "CSI1", 4)) probes++;
        }
        frame_t f;
        if (xQueueReceive(frames, &f, pdMS_TO_TICKS(100)) &&
            !memcmp(f.mac, ap.bssid, 6) && f.ms >= m.last + 35 &&
            sample(&m, f.iq, f.ms)) {
            emit(!m.ready ? "calibrating" : m.active ? "motion" : "quiet", &m, f.rssi, f.ms);
            report = now();
        }
        if (now() - report >= 1500) {
            status("no_signal");
            report = now();
        }
    }
}
