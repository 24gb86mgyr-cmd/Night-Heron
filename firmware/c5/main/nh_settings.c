#include "nh_settings.h"

#include <string.h>

#include "esp_log.h"
#include "nvs.h"
#include "nvs_flash.h"

#define PART "nhcfg"
static const char *TAG = "nh_cfg";

/* The Zigbee and OpenThread stacks only *open* their storage partition
 * (nvs_open_from_partition) and abort if it is not initialized, so both are
 * initialized here on every boot and left initialized.
 *
 * Formatting is allowed only on the first boot of this layout (no marker in
 * nhcfg yet): after an upgrade from another layout these regions can hold
 * leftover bytes that are not NVS. After that, an unreadable partition is never
 * erased automatically (it may hold a real network); it is reported instead and
 * that stack is not started, so the C5 stays up and reachable. */
static bool s_storage_ready[2];
static const char *const s_stack_parts[2] = {"zbstore", "otstore"};

static void prepare_stack_storage(void)
{
    nvs_handle_t h;
    uint8_t done = 0;
    bool marker = nvs_open_from_partition(PART, "nhlayout", NVS_READWRITE, &h) == ESP_OK;
    bool first = marker && !(nvs_get_u8(h, "v1", &done) == ESP_OK && done);
    for (size_t i = 0; i < 2; ++i) {
        esp_err_t e = nvs_flash_init_partition(s_stack_parts[i]);
        if (e != ESP_OK && e != ESP_ERR_NOT_FOUND && first) {
            ESP_LOGW(TAG, "first boot of this layout: %s is not NVS (%s); formatting it", s_stack_parts[i], esp_err_to_name(e));
            if (nvs_flash_erase_partition(s_stack_parts[i]) == ESP_OK) e = nvs_flash_init_partition(s_stack_parts[i]);
        } else if (e != ESP_OK && e != ESP_ERR_NOT_FOUND) {
            ESP_LOGE(TAG, "%s unreadable (%s); not erased automatically", s_stack_parts[i], esp_err_to_name(e));
        }
        s_storage_ready[i] = e == ESP_OK;
    }
    if (first) {
        nvs_set_u8(h, "v1", 1);
        nvs_commit(h);
    }
    if (marker) nvs_close(h);
}

bool nh_settings_storage_ready(const char *partition)
{
    for (size_t i = 0; i < 2; ++i) {
        if (!strcmp(partition, s_stack_parts[i])) return s_storage_ready[i];
    }
    return false;
}

esp_err_t nh_settings_init(void)
{
    esp_err_t err = nvs_flash_init_partition(PART);
    if (err != ESP_OK && err != ESP_ERR_NOT_FOUND) {
        /* nhcfg holds only settings that are re-provisioned over USB (Wi-Fi,
         * key), so any unreadable state resets it. Only our own partition is
         * ever erased, never the legacy `nvs`. */
        ESP_LOGW(TAG, "nhcfg unreadable (%s); reinitializing nhcfg only", esp_err_to_name(err));
        err = nvs_flash_erase_partition(PART); /* never abort: a C5 without settings still boots */
        if (err == ESP_OK) err = nvs_flash_init_partition(PART);
    }
    if (err == ESP_OK) prepare_stack_storage();
    return err;
}

static esp_err_t open_ns(const char *ns, nvs_open_mode_t mode, nvs_handle_t *h)
{
    return nvs_open_from_partition(PART, ns, mode, h);
}

esp_err_t nh_settings_blob_get(const char *ns, const char *key, void *buf, size_t *len)
{
    nvs_handle_t h;
    esp_err_t err = open_ns(ns, NVS_READONLY, &h);
    if (err != ESP_OK) return err;
    err = nvs_get_blob(h, key, buf, len);
    nvs_close(h);
    return err;
}

esp_err_t nh_settings_blob_set(const char *ns, const char *key, const void *buf, size_t len)
{
    nvs_handle_t h;
    esp_err_t err = open_ns(ns, NVS_READWRITE, &h);
    if (err != ESP_OK) return err;
    err = nvs_set_blob(h, key, buf, len);
    if (err == ESP_OK) err = nvs_commit(h);
    nvs_close(h);
    return err;
}

esp_err_t nh_settings_blob_erase(const char *ns, const char *key)
{
    nvs_handle_t h;
    esp_err_t err = open_ns(ns, NVS_READWRITE, &h);
    if (err != ESP_OK) return err;
    err = nvs_erase_key(h, key);
    if (err == ESP_ERR_NVS_NOT_FOUND) err = ESP_OK;
    if (err == ESP_OK) err = nvs_commit(h);
    nvs_close(h);
    return err;
}

bool nh_settings_wifi(nh_wifi_cfg_t *out)
{
    memset(out, 0, sizeof *out);
    size_t len = sizeof *out;
    if (nh_settings_blob_get("nhwifi", "cfg", out, &len) != ESP_OK || len != sizeof *out) {
        memset(out, 0, sizeof *out);
        return false;
    }
    out->ssid[32] = 0;
    out->pass[64] = 0;
    return out->ssid[0] != 0;
}

esp_err_t nh_settings_set_wifi(const char *ssid, const char *pass)
{
    nh_wifi_cfg_t c;
    nh_settings_wifi(&c); /* keep IP settings */
    memset(c.ssid, 0, sizeof c.ssid);
    memset(c.pass, 0, sizeof c.pass);
    strncpy(c.ssid, ssid, 32);
    strncpy(c.pass, pass ? pass : "", 64);
    esp_err_t err = nh_settings_blob_set("nhwifi", "cfg", &c, sizeof c);
    memset(&c, 0, sizeof c);
    return err;
}

esp_err_t nh_settings_set_ip(bool static_ip, uint32_t ip, uint32_t gw, uint32_t mask)
{
    nh_wifi_cfg_t c;
    nh_settings_wifi(&c);
    c.static_ip = static_ip;
    c.ip = ip;
    c.gw = gw;
    c.mask = mask;
    esp_err_t err = nh_settings_blob_set("nhwifi", "cfg", &c, sizeof c);
    memset(&c, 0, sizeof c);
    return err;
}

esp_err_t nh_settings_clear_wifi(void)
{
    return nh_settings_blob_erase("nhwifi", "cfg");
}

bool nh_settings_key(uint8_t key[32])
{
    size_t len = 32;
    return nh_settings_blob_get("nhauth", "k", key, &len) == ESP_OK && len == 32;
}

esp_err_t nh_settings_set_key(const uint8_t key[32])
{
    return nh_settings_blob_set("nhauth", "k", key, 32);
}

esp_err_t nh_settings_clear_key(void)
{
    return nh_settings_blob_erase("nhauth", "k");
}
