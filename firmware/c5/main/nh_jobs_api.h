/*
 * Night Heron SENTINEL mesh firmware - locked job helpers used by the radio
 * engines (from their stack callbacks) and the dispatcher. Each helper takes
 * the application lock internally; never call them while holding a radio
 * stack lock *and* expecting to be called back synchronously with the app
 * lock held (the app lock is never held across a radio stack call).
 */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#include "nh_jobs.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Creates a running job and admits it to the radio governor in one step. */
nh_code_t nh_job_begin(const char *op, const char *args, nh_owner_t owner, uint32_t timeout_ms, bool mutation,
                       uint32_t *id);
/* Finishes the job (if still running) and releases the governor. */
void nh_job_end(uint32_t id, nh_job_state_t st, nh_code_t code, const char *detail);
/* Appends a JSON record to a running job. */
bool nh_job_add(uint32_t id, const char *record);
bool nh_job_running(uint32_t id);
bool nh_job_cancelled(uint32_t id);
uint16_t nh_job_records(uint32_t id);
/* Called periodically: times out overdue jobs and expires old ones. */
void nh_jobs_service(void);

#ifdef __cplusplus
}
#endif
