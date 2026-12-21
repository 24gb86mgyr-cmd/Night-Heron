/*
 * Night Heron SENTINEL mesh firmware - application entry.
 *
 * Boot order: nhcfg settings -> application state (random boot id, governor,
 * jobs, auth key) -> Wi-Fi station (+ coexistence in mesh profiles) -> framed
 * TCP service -> management console -> radio engine. The radio engine never
 * forms, joins or opens a network on its own: membership that already exists
 * in the engine's dataset is resumed, everything else waits for an explicit,
 * authorized request.
 */
#include <string.h>

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_random.h"
#include "bootloader_random.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nh_app.h"
#include "nh_jobs_api.h"
#include "nh_settings.h"

static const char *TAG = "nh_main";
nh_app_t g_nh;

uint32_t nh_now_ms(void)
{
    return (uint32_t)(esp_timer_get_time() / 1000);
}

void nh_lock(void)
{
    xSemaphoreTake(g_nh.mx, portMAX_DELAY);
}

void nh_unlock(void)
{
    xSemaphoreGive(g_nh.mx);
}

void *nh_job_alloc(size_t n)
{
    void *p = heap_caps_malloc(n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    return p ? p : heap_caps_malloc(n, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
}

void nh_job_release(void *p)
{
    heap_caps_free(p);
}

/* ---- locked job helpers --------------------------------------------------- */

nh_code_t nh_job_begin(const char *op, const char *args, nh_owner_t owner, uint32_t timeout_ms, bool mutation,
                       uint32_t *id)
{
    nh_code_t code;
    uint32_t now = nh_now_ms();
    nh_lock();
    if (!(g_nh.gov.allowed & NH_OWNER_BIT(owner))) {
        ++g_nh.gov.denials;
        nh_unlock();
        return NH_CODE_UNSUPPORTED;
    }
    if (g_nh.gov.state != NH_GOV_READY) {
        code = nh_gov_admit(&g_nh.gov, owner, 0, now); /* reports BUSY / FAULT / UNSUPPORTED */
        nh_unlock();
        return code == NH_CODE_OK ? NH_CODE_BUSY : code;
    }
    nh_job_t *j = nh_jobs_create(&g_nh.jobs, op, args, owner, now, timeout_ms, &code);
    if (!j) {
        nh_unlock();
        return code;
    }
    code = nh_gov_admit(&g_nh.gov, owner, j->id, now);
    if (code != NH_CODE_OK) {
        nh_jobs_finish(j, NH_JOB_FAILED, code, "governor refused", now);
        nh_unlock();
        return code;
    }
    j->mutation = mutation;
    *id = j->id;
    nh_unlock();
    return NH_CODE_OK;
}

/* Caller holds the app lock. Inspect the async owner before releasing it,
 * in the same critical section as the terminal job transition. */
static void job_radio_finished_locked(uint32_t id, uint32_t now)
{
    bool pending = nh_engine && nh_engine->radio_pending_locked && nh_engine->radio_pending_locked(id);
    nh_gov_job_finished(&g_nh.gov, id, pending, now);
}

void nh_job_end(uint32_t id, nh_job_state_t st, nh_code_t code, const char *detail)
{
    uint32_t now = nh_now_ms();
    nh_lock();
    nh_job_t *j = nh_jobs_find(&g_nh.jobs, id);
    if (j) nh_jobs_finish(j, st, code, detail, now);
    job_radio_finished_locked(id, now);
    nh_unlock();
}

bool nh_job_add(uint32_t id, const char *rec)
{
    nh_lock();
    nh_job_t *j = nh_jobs_find(&g_nh.jobs, id);
    bool ok = j && nh_jobs_record(j, rec);
    nh_unlock();
    return ok;
}

bool nh_job_running(uint32_t id)
{
    nh_lock();
    nh_job_t *j = nh_jobs_find(&g_nh.jobs, id);
    bool r = j && j->state == NH_JOB_RUNNING;
    nh_unlock();
    return r;
}

bool nh_job_cancelled(uint32_t id)
{
    nh_lock();
    nh_job_t *j = nh_jobs_find(&g_nh.jobs, id);
    bool r = !j || j->state != NH_JOB_RUNNING || j->cancel;
    nh_unlock();
    return r;
}

uint16_t nh_job_records(uint32_t id)
{
    nh_lock();
    nh_job_t *j = nh_jobs_find(&g_nh.jobs, id);
    uint16_t n = j ? j->nrec : 0;
    nh_unlock();
    return n;
}

void nh_jobs_service(void)
{
    uint32_t now = nh_now_ms();
    nh_lock();
    uint32_t timed_out = nh_jobs_tick(&g_nh.jobs, now);
    if (timed_out) job_radio_finished_locked(timed_out, now);
    nh_unlock();
    if (timed_out && nh_engine && nh_engine->abort) nh_engine->abort(timed_out);
}

static void service_task(void *arg)
{
    (void)arg;
    for (;;) {
        vTaskDelay(pdMS_TO_TICKS(250));
        nh_jobs_service();
    }
}

/* The boot id separates replay domains for signed MESH X requests (the
 * counter restarts each boot), so it must not repeat. The RF subsystem is not
 * up yet, so the hardware RNG is seeded from the SAR ADC entropy source, and
 * the result is mixed with a persisted boot counter and checked against the
 * previous boot's id. */
static uint32_t new_boot_id(bool settings_ok)
{
    struct { uint32_t count, last; } rec = {0, 0};
    size_t len = sizeof rec;
    if (settings_ok && (nh_settings_blob_get("nhboot", "rec", &rec, &len) != ESP_OK || len != sizeof rec)) {
        rec.count = rec.last = 0;
    }
    uint32_t id = 0;
    bootloader_random_enable();
    do {
        id = esp_random() ^ ((rec.count + 1) * 2654435761u);
    } while (id == 0 || id == rec.last);
    bootloader_random_disable();
    rec.count += 1;
    rec.last = id;
    if (settings_ok) nh_settings_blob_set("nhboot", "rec", &rec, sizeof rec);
    return id;
}

void app_main(void)
{
    ESP_LOGI(TAG, "Night Heron SENTINEL %s", NH_FW_ID);
    g_nh.mx = xSemaphoreCreateMutex();
    esp_err_t err = nh_settings_init();
    g_nh.boot = new_boot_id(err == ESP_OK);
    g_nh.auth.boot = g_nh.boot;
    uint32_t now = nh_now_ms();
    uint8_t allowed = NH_OWNER_BIT(NH_OWNER_WIFI_DIAG);
#if CONFIG_NH_PROFILE_ZIGBEE
    allowed = NH_OWNER_BIT(NH_OWNER_ZIGBEE);
#elif CONFIG_NH_PROFILE_THREAD
    allowed = NH_OWNER_BIT(NH_OWNER_THREAD);
#endif
    nh_gov_init(&g_nh.gov, allowed, now);
    nh_jobs_init(&g_nh.jobs, g_nh.boot, nh_job_alloc, nh_job_release);

    if (err != ESP_OK) {
        ESP_LOGE(TAG, "nhcfg partition unavailable: %s", esp_err_to_name(err));
    } else {
        uint8_t k[32];
        g_nh.auth.have_key = nh_settings_key(k);
        if (g_nh.auth.have_key) memcpy(g_nh.auth.key, k, 32);
        memset(k, 0, sizeof k);
    }

    bool mesh = NH_MESH_PROFILE;
    nh_wifi_start(mesh);
    nh_server_start();
    nh_console_start();
    xTaskCreate(service_task, "nh_service", 3072, NULL, 4, NULL);
    nh_engine_init();
    ESP_LOGI(TAG, "boot=%08lx profile=%s ready", (unsigned long)g_nh.boot, NH_PROFILE_NAME);
}
