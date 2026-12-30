// Isolated compile/link capability probe. Not operational Night-Heron firmware.
// No Wi-Fi, sockets, pairing, secrets, flash writes or command execution.
#include <Arduino.h>
#include <sdkconfig.h>
#include <esp_arduino_version.h>
#include <esp_idf_version.h>
#include <esp_system.h>
#include <esp_random.h>
#include <mbedtls/build_info.h>
#include <mbedtls/version.h>
#include <mbedtls/ssl.h>
#include <mbedtls/ssl_ciphersuites.h>
#include <mbedtls/platform_util.h>

#define NH_STR_HELPER(x) #x
#define NH_STR(x) NH_STR_HELPER(x)

#pragma message("NH TLS PROBE Arduino core: " ESP_ARDUINO_VERSION_STR)
#pragma message("NH TLS PROBE IDF headers: " NH_STR(ESP_IDF_VERSION_MAJOR) "." NH_STR(ESP_IDF_VERSION_MINOR) "." NH_STR(ESP_IDF_VERSION_PATCH))
#ifdef MBEDTLS_VERSION_STRING_FULL
#pragma message("NH TLS PROBE mbedTLS headers: " MBEDTLS_VERSION_STRING_FULL)
#endif

#if defined(NH_TLS_ROLE_CLIENT) == defined(NH_TLS_ROLE_SERVER)
#error "Select exactly one UPLINK TLS endpoint role"
#endif
#if !defined(MBEDTLS_SSL_TLS_C) || !defined(MBEDTLS_SSL_PROTO_TLS1_2)
#error "NH TLS PROBE: TLS 1.2 is not enabled in this target SDK"
#endif
#if !defined(MBEDTLS_KEY_EXCHANGE_PSK_ENABLED)
#error "NH TLS PROBE: TLS 1.2 PSK exchange is not enabled; qualify another authenticated TLS mode"
#endif
#if !defined(MBEDTLS_AES_C) || !defined(MBEDTLS_GCM_C)
#error "NH TLS PROBE: AES/GCM features not enabled for the selected PSK-AEAD reference"
#endif
#if defined(MBEDTLS_PSK_MAX_LEN) && MBEDTLS_PSK_MAX_LEN < 32
#error "NH TLS PROBE: configured PSK length cannot accommodate 256-bit key"
#endif
#if defined(NH_TLS_ROLE_CLIENT)
#if !defined(CONFIG_IDF_TARGET_ESP32S3) || !defined(MBEDTLS_SSL_CLI_C)
#error "NH TLS PROBE: wrong target or missing TLS client capability"
#endif
#if ESP_ARDUINO_VERSION != ESP_ARDUINO_VERSION_VAL(3,3,7)
#error "NH TLS PROBE: unexpected ADV Arduino core (expected 3.3.7)"
#endif
#pragma message("NH TLS PROBE: ESP32-S3 TLS 1.2 PSK client/AES-GCM header checks PASS")
constexpr int role=MBEDTLS_SSL_IS_CLIENT;
#else
#if !defined(CONFIG_IDF_TARGET_ESP32P4) || !defined(MBEDTLS_SSL_SRV_C)
#error "NH TLS PROBE: wrong target or missing TLS server capability"
#endif
#if ESP_ARDUINO_VERSION != ESP_ARDUINO_VERSION_VAL(3,3,6)
#error "NH TLS PROBE: unexpected P4 Arduino core (expected 3.3.6)"
#endif
#pragma message("NH TLS PROBE: ESP32-P4 TLS 1.2 PSK server/AES-GCM header checks PASS")
constexpr int role=MBEDTLS_SSL_IS_SERVER;
#endif

// Compile/link the actual library calls for the selected endpoint. If this
// test binary were deliberately run on a sacrificial board (not authorized),
// setup would only configure/free an unconnected in-memory TLS object.
static int probeLibrary() {
    static const int suites[]={MBEDTLS_TLS_PSK_WITH_AES_128_GCM_SHA256,0};
    const int *available=mbedtls_ssl_list_ciphersuites();
    bool present=false;
    if(available) for(;*available;++available) if(*available==suites[0]) present=true;
    if(!present) return -1;

    unsigned char temporary[32]{};
    esp_fill_random(temporary,sizeof temporary);
    static const unsigned char identity[]="NH-COMPILE-PROBE";
    mbedtls_ssl_config conf;
    mbedtls_ssl_context ssl;
    mbedtls_ssl_config_init(&conf);
    mbedtls_ssl_init(&ssl);
    int result=mbedtls_ssl_config_defaults(&conf,role,MBEDTLS_SSL_TRANSPORT_STREAM,MBEDTLS_SSL_PRESET_DEFAULT);
    if(result==0) {
        mbedtls_ssl_conf_ciphersuites(&conf,suites);
        result=mbedtls_ssl_conf_psk(&conf,temporary,sizeof temporary,identity,sizeof identity-1);
    }
    if(result==0) result=mbedtls_ssl_setup(&ssl,&conf);
    mbedtls_ssl_free(&ssl);
    mbedtls_ssl_config_free(&conf);
    mbedtls_platform_zeroize(temporary,sizeof temporary);
    return result; // Never print the temporary fixture key.
}

void setup() {
    Serial.begin(115200);
    const int result=probeLibrary();
    Serial.printf("NH TLS memory-only probe status=%d, IDF=%s\n",result,esp_get_idf_version());
}
void loop() { delay(1000); }
