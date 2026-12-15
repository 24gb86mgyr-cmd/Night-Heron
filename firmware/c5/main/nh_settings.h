/*
 * Night Heron SENTINEL mesh firmware - persistent settings in the `nhcfg`
 * NVS partition. Secrets (Wi-Fi passphrase, authentication key) are written
 * only from the local USB console and are never printed back.
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    char     ssid[33];
    char     pass[65];
    bool     static_ip;
    uint32_t ip, gw, mask; /* network byte order */
} nh_wifi_cfg_t;

esp_err_t nh_settings_init(void);
/* True when a stack storage partition ("zbstore", "otstore") is initialized and
 * may be handed to its stack; false means do not start that stack. */
bool nh_settings_storage_ready(const char *partition);
bool nh_settings_wifi(nh_wifi_cfg_t *out);
esp_err_t nh_settings_set_wifi(const char *ssid, const char *pass);
esp_err_t nh_settings_set_ip(bool static_ip, uint32_t ip, uint32_t gw, uint32_t mask);
esp_err_t nh_settings_clear_wifi(void);
bool nh_settings_key(uint8_t key[32]);
esp_err_t nh_settings_set_key(const uint8_t key[32]);
esp_err_t nh_settings_clear_key(void);
/* Opaque blobs for engines (e.g. the Zigbee device inventory). */
esp_err_t nh_settings_blob_get(const char *ns, const char *key, void *buf, size_t *len);
esp_err_t nh_settings_blob_set(const char *ns, const char *key, const void *buf, size_t len);
esp_err_t nh_settings_blob_erase(const char *ns, const char *key);

#ifdef __cplusplus
}
#endif
