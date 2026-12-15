/*
 * Night Heron SENTINEL mesh firmware - local management console.
 *
 * Reads lines from UART0 (the board's UART USB-C port, 115200 8N1) and from
 * the native USB-Serial/JTAG port. Physical access is the authorization:
 * credential provisioning, the authentication key and every mesh mutation are
 * available here without a MAC. Secrets are accepted but never printed back,
 * except a freshly generated key which is shown exactly once so it can be
 * entered on PHOSPHOR.
 */
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "driver/uart.h"
#include "driver/usb_serial_jtag.h"
#include "esp_log.h"
#include "esp_random.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lwip/inet.h"
#include "nh_app.h"
#include "nh_auth.h"
#include "nh_proto.h"
#include "nh_settings.h"

typedef enum { PORT_UART, PORT_USB } port_t;

static void port_write(port_t p, const char *s, size_t n)
{
    if (p == PORT_UART) {
        uart_write_bytes(UART_NUM_0, s, n);
    } else {
        usb_serial_jtag_write_bytes(s, n, pdMS_TO_TICKS(50));
    }
}

static void port_puts(port_t p, const char *s)
{
    port_write(p, s, strlen(s));
}

/* Quote-aware split that preserves case: WIFI SET "My Network" "pass phrase" */
static int split_quoted(char *s, char **argv, int max)
{
    int argc = 0;
    char *p = s;
    while (*p && argc < max) {
        while (*p == ' ') ++p;
        if (!*p) break;
        if (*p == '"') {
            argv[argc++] = ++p;
            char *e = strchr(p, '"');
            if (!e) return -1;
            *e = 0;
            p = e + 1;
        } else {
            argv[argc++] = p;
            while (*p && *p != ' ') ++p;
            if (*p) *p++ = 0;
        }
    }
    return argc;
}

static bool ieq(const char *a, const char *b)
{
    for (; *a && *b; ++a, ++b) {
        if (toupper((unsigned char)*a) != toupper((unsigned char)*b)) return false;
    }
    return *a == *b;
}

static void reload_key(void)
{
    uint8_t k[32];
    bool have = nh_settings_key(k);
    nh_lock();
    memcpy(g_nh.auth.key, have ? k : (uint8_t[32]){0}, 32);
    g_nh.auth.have_key = have;
    nh_unlock();
    memset(k, 0, sizeof k);
}

static const char HELP[] =
    "LOCAL MANAGEMENT (USB/UART, physical access)\n"
    "  WIFI SET \"ssid\" \"passphrase\"   WIFI CLEAR   WIFI STATUS\n"
    "  IP STATIC <ip> <gateway> <mask>  IP DHCP\n"
    "  KEY GEN (shown once)  KEY SET <64 hex>  KEY CLEAR  KEY STATUS\n"
    "  TH DATASET SET <hex TLVs>  TH DATASET CLEAR   (thread profile)\n"
    "  REBOOT\n"
    "Any framed command also works here, e.g. PING, VERSION, MESH CAPS,\n"
    "MESH STATUS, MESH START ZB SCAN, and mutations without a MAC:\n"
    "  ZB FORM <11-26>  ZB PERMIT <1-180>  ZB CLOSE  ZB LEAVE\n"
    "  ZB ON|OFF|TOGGLE <short> <ep>  ZB REPORT <short> <ep> <cluster> <attr> <min> <max>\n"
    "  TH FORM <11-26>  TH JOIN  TH LEAVE\n";

/* Returns true if handled. `raw` is modified. */
static bool local_command(char *raw, nh_out_t *out)
{
    char *argv[8];
    int argc = split_quoted(raw, argv, 8);
    if (argc < 0) {
        nh_out_line(out, "ERR unbalanced quotes");
        return true;
    }
    if (argc == 0) return true;
    if (ieq(argv[0], "HELP") && argc == 1) {
        nh_out_line(out, HELP);
        return false; /* also append the framed command list */
    }
    if (ieq(argv[0], "REBOOT") && argc == 1) {
        nh_out_line(out, "REBOOTING");
        return true;
    }
    if (ieq(argv[0], "WIFI") && argc >= 2) {
        if (ieq(argv[1], "SET") && (argc == 3 || argc == 4)) {
            size_t sl = strlen(argv[2]), pl = argc == 4 ? strlen(argv[3]) : 0;
            if (sl == 0 || sl > 32 || (pl && (pl < 8 || pl > 64))) {
                nh_out_line(out, "ERR SSID 1-32 chars; passphrase empty (open) or 8-64 chars");
            } else if (nh_settings_set_wifi(argv[2], argc == 4 ? argv[3] : "") == ESP_OK) {
                nh_out_linef(out, "WIFI SAVED ssid=\"%s\" passphrase=%s; reconnecting", argv[2],
                             pl ? "(set, not shown)" : "(open)");
                nh_wifi_reconfigure();
            } else {
                nh_out_line(out, "ERR save failed");
            }
            if (argc == 4) memset(argv[3], 0, pl);
            return true;
        }
        if (ieq(argv[1], "CLEAR") && argc == 2) {
            nh_out_line(out, nh_settings_clear_wifi() == ESP_OK ? "WIFI CLEARED" : "ERR clear failed");
            nh_wifi_reconfigure();
            return true;
        }
        if (ieq(argv[1], "STATUS") && argc == 2) {
            nh_wifi_status_text(out);
            return true;
        }
        return false;
    }
    if (ieq(argv[0], "IP") && argc >= 2) {
        if (ieq(argv[1], "DHCP") && argc == 2) {
            nh_out_line(out, nh_settings_set_ip(false, 0, 0, 0) == ESP_OK ? "IP DHCP SAVED" : "ERR save failed");
            nh_wifi_reconfigure();
            return true;
        }
        if (ieq(argv[1], "STATIC") && argc == 5) {
            struct in_addr ip, gw, mask;
            if (!inet_aton(argv[2], &ip) || !inet_aton(argv[3], &gw) || !inet_aton(argv[4], &mask)) {
                nh_out_line(out, "ERR use IP STATIC 10.0.0.92 10.0.0.1 255.255.255.0");
                return true;
            }
            nh_out_line(out, nh_settings_set_ip(true, ip.s_addr, gw.s_addr, mask.s_addr) == ESP_OK
                                 ? "IP STATIC SAVED; reconnecting"
                                 : "ERR save failed");
            nh_wifi_reconfigure();
            return true;
        }
        nh_out_line(out, "ERR IP STATIC <ip> <gw> <mask> | IP DHCP");
        return true;
    }
    if (ieq(argv[0], "KEY") && argc >= 2) {
        uint8_t k[32];
        char fp[9];
        if (ieq(argv[1], "GEN") && argc == 2) {
            esp_fill_random(k, sizeof k);
            if (nh_settings_set_key(k) != ESP_OK) {
                nh_out_line(out, "ERR save failed");
            } else {
                char hex[65];
                for (int i = 0; i < 32; ++i) snprintf(hex + 2 * i, 3, "%02x", k[i]);
                nh_auth_fingerprint(k, fp);
                nh_out_linef(out, "KEY=%s", hex);
                nh_out_linef(out, "FINGERPRINT=%s", fp);
                nh_out_line(out, "Shown once. On PHOSPHOR (USB CLI): ZT KEY SET <key>. Then clear this screen.");
                memset(hex, 0, sizeof hex);
                reload_key();
            }
        } else if (ieq(argv[1], "SET") && argc == 3) {
            if (!nh_hex_to_bytes(argv[2], k, 32)) {
                nh_out_line(out, "ERR key must be 64 hex digits");
            } else if (nh_settings_set_key(k) != ESP_OK) {
                nh_out_line(out, "ERR save failed");
            } else {
                nh_auth_fingerprint(k, fp);
                nh_out_linef(out, "KEY SAVED FINGERPRINT=%s", fp);
                reload_key();
            }
            memset(argv[2], 0, strlen(argv[2]));
        } else if (ieq(argv[1], "CLEAR") && argc == 2) {
            nh_out_line(out, nh_settings_clear_key() == ESP_OK ? "KEY CLEARED; TCP mutations disabled" : "ERR clear failed");
            reload_key();
        } else if (ieq(argv[1], "STATUS") && argc == 2) {
            if (nh_settings_key(k)) {
                nh_auth_fingerprint(k, fp);
                nh_out_linef(out, "KEY=PRESENT FINGERPRINT=%s LAST_CTR=%lu", fp, (unsigned long)g_nh.auth.last_ctr);
            } else {
                nh_out_line(out, "KEY=ABSENT (TCP mutations are refused)");
            }
        } else {
            nh_out_line(out, "ERR KEY GEN | KEY SET <64hex> | KEY CLEAR | KEY STATUS");
        }
        memset(k, 0, sizeof k);
        return true;
    }
    if (argc >= 2 && ieq(argv[0], "TH") && ieq(argv[1], "DATASET")) {
        for (int i = 0; i < argc; ++i) {
            for (char *p = argv[i]; *p; ++p) *p = (char)toupper((unsigned char)*p);
        }
        if (nh_engine->local && nh_engine->local(argc, argv, out)) return true;
        nh_out_line(out, "ERR UNSUPPORTED: dataset provisioning exists only in the thread profile");
        return true;
    }
    return false;
}

typedef struct {
    port_t port;
} console_arg_t;

static void console_task(void *arg)
{
    port_t port = ((console_arg_t *)arg)->port;
    const char *via = port == PORT_UART ? "uart" : "usb";
    /* Long enough for "TH DATASET SET " plus a full 254-byte active dataset in
     * hex; anything longer is rejected whole, never truncated and executed. */
    enum { LINE_CAP = 560 };
    char *line = malloc(LINE_CAP), *raw = malloc(LINE_CAP), *body = malloc(NH_RESP_MAX);
    size_t n = 0;
    bool overlong = false;
    if (!line || !raw || !body) {
        free(line);
        free(raw);
        free(body);
        vTaskDelete(NULL);
        return;
    }
    vTaskDelay(pdMS_TO_TICKS(1500));
    port_puts(port, "\r\nNight Heron SENTINEL " NH_FW_ID " / HELP for commands\r\nnh> ");
    for (;;) {
        uint8_t c;
        int r = port == PORT_UART ? uart_read_bytes(UART_NUM_0, &c, 1, portMAX_DELAY)
                                  : usb_serial_jtag_read_bytes(&c, 1, portMAX_DELAY);
        if (r <= 0) continue;
        if (c == '\r' || c == '\n') {
            if (n == 0) {
                if (c == '\r') port_puts(port, "\r\nnh> ");
                continue;
            }
            line[n] = 0;
            n = 0;
            port_puts(port, "\r\n");
            if (overlong) {
                overlong = false;
                memset(line, 0, LINE_CAP);
                port_puts(port, "ERR line longer than 559 characters; nothing executed\r\nnh> ");
                continue;
            }
            nh_out_t out;
            nh_out_init(&out, body, NH_RESP_MAX);
            memcpy(raw, line, LINE_CAP);
            bool reboot = false;
            bool handled = local_command(raw, &out);
            if (handled && !strcmp(body, "REBOOTING\n")) reboot = true;
            if (!handled) {
                nh_ctx_t ctx = {.local = true, .via = via};
                nh_dispatch(line, &out, &ctx);
            }
            memset(line, 0, LINE_CAP);
            memset(raw, 0, LINE_CAP);
            for (char *p = body; *p; ++p) {
                if (*p == '\n') port_write(port, "\r", 1);
                port_write(port, p, 1);
            }
            memset(body, 0, NH_RESP_MAX); /* may have held a freshly generated key */
            port_puts(port, "nh> ");
            nh_lock();
            ++g_nh.console_requests;
            nh_unlock();
            if (reboot) {
                vTaskDelay(pdMS_TO_TICKS(300));
                esp_restart();
            }
            continue;
        }
        if (c == 0x08 || c == 0x7f) {
            if (n) {
                --n;
                port_puts(port, "\b \b");
            }
            continue;
        }
        if (c >= 0x20 && c <= 0x7e) {
            if (n + 1 < LINE_CAP) {
                line[n++] = (char)c;
                port_write(port, (const char *)&c, 1);
            } else {
                overlong = true;
            }
        }
    }
}

void nh_console_start(void)
{
    static console_arg_t uart_arg = {PORT_UART}, usb_arg = {PORT_USB};
    if (!uart_is_driver_installed(UART_NUM_0)) {
        uart_driver_install(UART_NUM_0, 512, 0, 0, NULL, 0);
    }
    usb_serial_jtag_driver_config_t ucfg = USB_SERIAL_JTAG_DRIVER_CONFIG_DEFAULT();
    if (!usb_serial_jtag_is_driver_installed()) usb_serial_jtag_driver_install(&ucfg);
    xTaskCreate(console_task, "nh_con_uart", 6144, &uart_arg, 4, NULL);
    xTaskCreate(console_task, "nh_con_usb", 6144, &usb_arg, 4, NULL);
}
