/*
 * Night Heron SENTINEL mesh firmware - engine for the general WEXP profile.
 * No IEEE 802.15.4 stack is linked into this image; every mesh request is
 * answered UNSUPPORTED by the dispatcher instead of being imitated.
 */
#include "nh_app.h"

#if CONFIG_NH_PROFILE_WEXP

static const nh_engine_t s_engine = {
    .proto = NULL,
    .features = "wifi.scan24 wifi.scan5",
};

const nh_engine_t *nh_engine = &s_engine;

void nh_engine_init(void)
{
    nh_lock();
    nh_gov_ready(&g_nh.gov, nh_now_ms());
    nh_unlock();
}

#endif
