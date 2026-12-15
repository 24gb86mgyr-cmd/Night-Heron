/*
 * Night Heron SENTINEL mesh firmware - framed one-shot TCP service (port 2323).
 *
 * Each connection carries exactly one "@C5 <id> <command>" request and gets
 * one BEGIN/END frame back, then the connection is closed. Two worker tasks
 * serve connections so a slow request (a legacy synchronous scan) does not
 * starve a PING from another client. There is no interactive shell and no
 * persistent session state. This port never accepts mutations except as an
 * authenticated MESH X request.
 */
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "lwip/sockets.h"
#include "nh_app.h"
#include "nh_proto.h"

static const char *TAG = "nh_tcp";
static QueueHandle_t s_conns;

static void *big_alloc(size_t n)
{
    void *p = heap_caps_malloc(n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    return p ? p : heap_caps_malloc(n, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
}

static bool send_all(int fd, const char *p, size_t n)
{
    while (n) {
        int w = send(fd, p, n, 0);
        if (w < 0) {
            if (errno == EINTR) continue;
            return false;
        }
        p += w;
        n -= (size_t)w;
    }
    return true;
}

/* Reads one line (without the newline). Returns length, or -1 on timeout,
 * close or overflow. The whole line must arrive within 3 s: SO_RCVTIMEO alone
 * is per recv, so a client trickling one byte at a time could otherwise hold
 * a worker for minutes. */
static int read_line(int fd, char *buf, size_t cap)
{
    size_t n = 0;
    const uint32_t start = nh_now_ms();
    while (n + 1 < cap) {
        uint32_t used = nh_now_ms() - start;
        if (used >= 3000) return -1;
        struct timeval tv = {.tv_sec = 0, .tv_usec = (suseconds_t)((3000 - used) * 1000)};
        if (tv.tv_usec >= 1000000) {
            tv.tv_sec = tv.tv_usec / 1000000;
            tv.tv_usec %= 1000000;
        }
        setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
        char c;
        int r = recv(fd, &c, 1, 0);
        if (r <= 0) return -1;
        if (c == '\n') {
            buf[n] = 0;
            return (int)n;
        }
        buf[n++] = c;
    }
    return -1;
}

static void serve(int fd, char *body, char *frame)
{
    struct timeval tv = {.tv_sec = 3, .tv_usec = 0};
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    struct timeval stv = {.tv_sec = 10, .tv_usec = 0};
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &stv, sizeof stv);
    char line[NH_REQ_LINE_MAX + 8];
    int n = read_line(fd, line, sizeof line);
    if (n < 0) {
        static const char msg[] = "ERR request timeout or line too long; send @C5 <8hex> <command>\n";
        send_all(fd, msg, sizeof msg - 1);
        nh_lock();
        ++g_nh.tcp_rejects;
        nh_unlock();
        return;
    }
    nh_req_t req;
    nh_req_status_t st = nh_req_parse(line, &req);
    if (st != NH_REQ_OK) {
        /* No frame can be correlated without a valid id: plain text, close. */
        const char *msg = st == NH_REQ_NOT_FRAMED ? "ERR framed requests only: @C5 <8hex> <command>\n"
                          : st == NH_REQ_BAD_ID   ? "ERR request id must be 8 hex digits\n"
                                                  : "ERR command must be 1-115 printable ASCII characters\n";
        send_all(fd, msg, strlen(msg));
        nh_lock();
        ++g_nh.tcp_rejects;
        nh_unlock();
        return;
    }
    nh_out_t out;
    nh_out_init(&out, body, NH_RESP_MAX);
    nh_ctx_t ctx = {.local = false, .via = "tcp"};
    nh_dispatch(req.cmd, &out, &ctx);
    if (out.truncated) nh_out_line(&out, "ERR response truncated");
    size_t len = nh_frame_write(req.id, body, frame, NH_RESP_MAX + 256);
    send_all(fd, frame, len);
    nh_lock();
    ++g_nh.tcp_requests;
    nh_unlock();
}

static void worker(void *arg)
{
    (void)arg;
    char *body = big_alloc(NH_RESP_MAX);
    char *frame = big_alloc(NH_RESP_MAX + 256);
    if (!body || !frame) {
        ESP_LOGE(TAG, "no memory for worker buffers");
        vTaskDelete(NULL);
        return;
    }
    for (;;) {
        int fd;
        if (xQueueReceive(s_conns, &fd, portMAX_DELAY) != pdTRUE) continue;
        serve(fd, body, frame);
        shutdown(fd, SHUT_RDWR);
        close(fd);
    }
}

static void acceptor(void *arg)
{
    (void)arg;
    for (;;) {
        int ls = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (ls < 0) {
            vTaskDelay(pdMS_TO_TICKS(1000));
            continue;
        }
        int one = 1;
        setsockopt(ls, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
        struct sockaddr_in a = {.sin_family = AF_INET, .sin_port = htons(CONFIG_NH_TCP_PORT),
                                .sin_addr.s_addr = htonl(INADDR_ANY)};
        if (bind(ls, (struct sockaddr *)&a, sizeof a) != 0 || listen(ls, 4) != 0) {
            ESP_LOGE(TAG, "bind/listen failed errno=%d", errno);
            close(ls);
            vTaskDelay(pdMS_TO_TICKS(2000));
            continue;
        }
        ESP_LOGI(TAG, "framed service listening on %d", CONFIG_NH_TCP_PORT);
        for (;;) {
            struct sockaddr_in peer;
            socklen_t pl = sizeof peer;
            int fd = accept(ls, (struct sockaddr *)&peer, &pl);
            if (fd < 0) {
                if (errno == EINTR) continue;
                break;
            }
            int nodelay = 1;
            setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &nodelay, sizeof nodelay);
            if (xQueueSend(s_conns, &fd, 0) != pdTRUE) {
                static const char busy[] = "ERR server busy; retry\n";
                send(fd, busy, sizeof busy - 1, 0);
                close(fd);
            }
        }
        close(ls);
    }
}

void nh_server_start(void)
{
    s_conns = xQueueCreate(4, sizeof(int));
    xTaskCreate(worker, "nh_tcp_w1", 6144, NULL, 5, NULL);
    xTaskCreate(worker, "nh_tcp_w2", 6144, NULL, 5, NULL);
    xTaskCreate(acceptor, "nh_tcp_acc", 3072, NULL, 5, NULL);
}
