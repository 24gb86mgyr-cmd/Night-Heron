/*
 * Night Heron SENTINEL mesh firmware - Wi-Fi station for the framed TCP/2323
 * service. Credentials come from the nhcfg partition (USB console only); the
 * Wi-Fi driver itself keeps nothing in flash. In mesh profiles software
 * coexistence is enabled and modem power save is used, as Espressif requires
 * for Wi-Fi + IEEE 802.15.4 on one RF path.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "lwip/inet.h"
#include "nh_app.h"
#include "nh_json.h"
#include "nh_settings.h"
#include "sdkconfig.h"
#if CONFIG_ESP_COEX_SW_COEXIST_ENABLE
#include "esp_coexist.h"
#endif

static const char *TAG = "nh_wifi";

static esp_netif_t *s_netif;
static esp_timer_handle_t s_retry;
static volatile bool s_connected, s_configured;
static uint32_t s_reconnects, s_backoff_ms = 1000;
static int s_last_reason;
static char s_ip[16] = "0.0.0.0";
static bool s_coexist;
static SemaphoreHandle_t s_scan_mx;

const char *nh_wifi_ip(void)
{
    return s_ip;
}

bool nh_wifi_connected(void)
{
    return s_connected;
}

static void retry_cb(void *arg)
{
    (void)arg;
    if (s_configured && !s_connected) esp_wifi_connect();
}

static void on_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    (void)arg;
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        if (s_configured) esp_wifi_connect();
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        wifi_event_sta_disconnected_t *d = (wifi_event_sta_disconnected_t *)data;
        s_last_reason = d ? d->reason : -1;
        s_connected = false;
        strcpy(s_ip, "0.0.0.0");
        ++s_reconnects;
        /* bounded exponential backoff: 1 s .. 30 s */
        esp_timer_stop(s_retry);
        esp_timer_start_once(s_retry, (uint64_t)s_backoff_ms * 1000);
        s_backoff_ms = s_backoff_ms >= 15000 ? 30000 : s_backoff_ms * 2;
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t *e = (ip_event_got_ip_t *)data;
        snprintf(s_ip, sizeof s_ip, IPSTR, IP2STR(&e->ip_info.ip));
        s_connected = true;
        s_backoff_ms = 1000;
        ESP_LOGI(TAG, "station up %s", s_ip);
    }
}

static void apply_config(void)
{
    nh_wifi_cfg_t c;
    s_configured = nh_settings_wifi(&c);
    if (!s_configured) {
        ESP_LOGW(TAG, "no Wi-Fi profile; provision with WIFI SET on the USB console");
        return;
    }
    wifi_config_t wc = {0};
    memcpy(wc.sta.ssid, c.ssid, strnlen(c.ssid, 32));
    memcpy(wc.sta.password, c.pass, strnlen(c.pass, 64));
    wc.sta.scan_method = WIFI_ALL_CHANNEL_SCAN;
    wc.sta.pmf_cfg.capable = true;
    wc.sta.pmf_cfg.required = false;
    esp_wifi_set_config(WIFI_IF_STA, &wc);
    memset(&wc, 0, sizeof wc);
    if (c.static_ip) {
        esp_netif_dhcpc_stop(s_netif);
        esp_netif_ip_info_t info = {0};
        info.ip.addr = c.ip;
        info.gw.addr = c.gw;
        info.netmask.addr = c.mask;
        esp_netif_set_ip_info(s_netif, &info);
    } else {
        esp_netif_dhcpc_start(s_netif);
    }
    memset(&c, 0, sizeof c);
}

void nh_wifi_start(bool coexist)
{
    s_coexist = coexist;
    s_scan_mx = xSemaphoreCreateMutex();
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    s_netif = esp_netif_create_default_wifi_sta();
    esp_netif_set_hostname(s_netif, "nh-sentinel");
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
    ESP_ERROR_CHECK(esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID, on_event, NULL, NULL));
    ESP_ERROR_CHECK(esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_event, NULL, NULL));
    const esp_timer_create_args_t t = {.callback = retry_cb, .name = "nh_wifi_retry"};
    ESP_ERROR_CHECK(esp_timer_create(&t, &s_retry));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    apply_config();
    ESP_ERROR_CHECK(esp_wifi_start());
#if CONFIG_ESP_COEX_SW_COEXIST_ENABLE
    if (coexist) {
        esp_coex_wifi_i154_enable();
    }
#endif
    esp_wifi_set_ps(coexist ? WIFI_PS_MIN_MODEM : WIFI_PS_NONE);
}

void nh_wifi_reconfigure(void)
{
    s_connected = false;
    esp_wifi_disconnect();
    apply_config();
    s_backoff_ms = 1000;
    if (s_configured) esp_wifi_connect();
}

static int rssi_now(void)
{
    wifi_ap_record_t ap;
    return (s_connected && esp_wifi_sta_get_ap_info(&ap) == ESP_OK) ? ap.rssi : 0;
}

static int channel_now(void)
{
    wifi_ap_record_t ap;
    return (s_connected && esp_wifi_sta_get_ap_info(&ap) == ESP_OK) ? ap.primary : 0;
}

void nh_wifi_status_text(nh_out_t *out)
{
    nh_out_linef(out, "WIFI=%s", s_connected ? "CONNECTED" : s_configured ? "RECONNECTING" : "NOT CONFIGURED");
    nh_out_linef(out, "IP=%s", s_ip);
    if (s_connected) nh_out_linef(out, "RSSI=%d CHANNEL=%d", rssi_now(), channel_now());
    nh_out_linef(out, "RECONNECTS=%lu LAST_REASON=%d COEXIST=%s", (unsigned long)s_reconnects, s_last_reason,
                 s_coexist ? "WIFI+802.15.4" : "OFF");
}

void nh_wifi_status_record(nh_out_t *out)
{
    char b[NH_JSON_LINE_MAX];
    nh_json_t j;
    nh_json_begin(&j, b, sizeof b);
    nh_json_str(&j, "t", "wifi");
    nh_json_bool(&j, "up", s_connected);
    nh_json_str(&j, "ip", s_ip);
    nh_json_int(&j, "rssi", rssi_now());
    nh_json_int(&j, "ch", channel_now());
    nh_json_uint(&j, "reconnects", s_reconnects);
    nh_json_int(&j, "reason", s_last_reason);
    nh_json_bool(&j, "coex", s_coexist);
    if (nh_json_end(&j)) nh_out_line(out, b);
}

static const char *auth_name(wifi_auth_mode_t a)
{
    switch (a) {
    case WIFI_AUTH_OPEN: return "OPEN";
    case WIFI_AUTH_WEP: return "WEP";
    case WIFI_AUTH_WPA_PSK: return "WPA";
    case WIFI_AUTH_WPA2_PSK: return "WPA2";
    case WIFI_AUTH_WPA_WPA2_PSK: return "WPA/WPA2";
    case WIFI_AUTH_WPA2_ENTERPRISE: return "WPA2-ENT";
    case WIFI_AUTH_WPA3_ENTERPRISE: return "WPA3-ENT";
    case WIFI_AUTH_WPA3_PSK: return "WPA3";
    case WIFI_AUTH_WPA2_WPA3_PSK: return "WPA2/WPA3";
    case WIFI_AUTH_WAPI_PSK: return "WAPI";
    case WIFI_AUTH_OWE: return "OWE";
    default: return "UNKNOWN";
    }
}

/* Same text contract as the WEXP v6/v7 bridge so PHOSPHOR's existing survey
 * parser (SurveyRows.h) accepts it unchanged. Band filtering is by observed
 * channel only; the band mode is never changed (that broke TCP in v5). */
nh_code_t nh_wifi_scan_text(bool five, nh_out_t *out)
{
    if (xSemaphoreTake(s_scan_mx, 0) != pdTRUE) return NH_CODE_BUSY;
    wifi_scan_config_t sc = {.show_hidden = true, .scan_type = WIFI_SCAN_TYPE_ACTIVE};
    esp_err_t err = esp_wifi_scan_start(&sc, true);
    if (err != ESP_OK) {
        xSemaphoreGive(s_scan_mx);
        nh_out_linef(out, "ERR scan failed: %s", esp_err_to_name(err));
        return NH_CODE_ERROR;
    }
    uint16_t n = 40;
    wifi_ap_record_t *ap = calloc(n, sizeof *ap);
    if (!ap) {
        esp_wifi_clear_ap_list();
        xSemaphoreGive(s_scan_mx);
        nh_out_line(out, "ERR no memory");
        return NH_CODE_ERROR;
    }
    esp_wifi_scan_get_ap_records(&n, ap);
    unsigned matching = 0;
    nh_out_linef(out, "C5 %s SCAN", five ? "5 GHz" : "2.4 GHz");
    for (uint16_t i = 0; i < n; ++i) {
        bool is5 = ap[i].primary > 14;
        if (is5 != five) continue;
        ++matching;
        char ssid[33];
        snprintf(ssid, sizeof ssid, "%s", (const char *)ap[i].ssid);
        /* SSIDs are attacker-chosen: no control bytes, no field separator, and
         * no '<' '>' so a name like "NH> x" cannot mimic the Cardputer prompt. */
        for (char *p = ssid; *p; ++p) {
            unsigned char u = (unsigned char)*p;
            if (u < 0x20 || u > 0x7e || u == '|' || u == '<' || u == '>') *p = '?';
        }
        if (!ssid[0]) snprintf(ssid, sizeof ssid, "<hidden>");
        nh_out_linef(out, "%s | BSSID: %02X:%02X:%02X:%02X:%02X:%02X | RSSI: %d | CH: %u | %s | %s", ssid,
                     ap[i].bssid[0], ap[i].bssid[1], ap[i].bssid[2], ap[i].bssid[3], ap[i].bssid[4],
                     ap[i].bssid[5], ap[i].rssi, ap[i].primary, is5 ? "5 GHz" : "2.4 GHz",
                     auth_name(ap[i].authmode));
    }
    free(ap);
    xSemaphoreGive(s_scan_mx);
    nh_out_linef(out, "Matching APs: %u", matching);
    nh_out_line(out, "SCAN COMPLETE");
    return NH_CODE_OK;
}
