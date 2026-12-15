# Sources compile only in the thread profile; requirements must not depend on
# Kconfig (ESP-IDF expands them before configuration is loaded).
set(srcs)
if(CONFIG_NH_PROFILE_THREAD)
    set(srcs "nh_thread.c")
endif()
idf_component_register(SRCS ${srcs}
                       INCLUDE_DIRS "include"
                       PRIV_INCLUDE_DIRS "../../main"
                       REQUIRES nh_core openthread
                       PRIV_REQUIRES esp_timer nvs_flash freertos vfs esp_netif)
