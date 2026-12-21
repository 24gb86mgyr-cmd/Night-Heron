#pragma once
/* An SDK operation may outlive its host job. This token is guarded by the
 * engine's app lock. A timeout/cancel abandons the job, not the radio. Only
 * the matching completion callback (or synchronous submission failure)
 * releases ownership. Reset/reboot clears the whole engine.
 */
#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint32_t job;
    uint32_t started;
    uint32_t channels;
    bool abandoned;
} nh_radio_pending_t;

static inline bool nh_radio_pending_matches(const nh_radio_pending_t *p, uint32_t job)
{
    return job != 0 && p->job == job;
}

static inline bool nh_radio_pending_begin(nh_radio_pending_t *p, uint32_t job, uint32_t now)
{
    if (p->job || !job) return false;
    *p = (nh_radio_pending_t){.job = job, .started = now};
    return true;
}

static inline bool nh_radio_pending_abandon(nh_radio_pending_t *p, uint32_t job)
{
    if (!nh_radio_pending_matches(p, job)) return false;
    p->abandoned = true;
    return true;
}

static inline bool nh_radio_pending_end(nh_radio_pending_t *p, uint32_t job)
{
    if (!nh_radio_pending_matches(p, job)) return false;
    *p = (nh_radio_pending_t){0};
    return true;
}

/* One real energy measurement per 802.15.4 channel. Never invent a row. */
static inline bool nh_radio_pending_channel(nh_radio_pending_t *p, uint32_t job, uint8_t channel)
{
    if (!nh_radio_pending_matches(p, job) || p->abandoned || channel < 11 || channel > 26) return false;
    uint32_t bit = 1u << channel;
    if (p->channels & bit) return false;
    p->channels |= bit;
    return true;
}
