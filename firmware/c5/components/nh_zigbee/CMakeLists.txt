# Sources compile only in the zigbee profile; requirements must not depend on
# Kconfig (ESP-IDF expands them before configuration is loaded).
set(srcs)
if(CONFIG_NH_PROFILE_ZIGBEE)
    set(srcs "nh_zigbee.c")
endif()
idf_component_register(SRCS ${srcs}
                       INCLUDE_DIRS "include"
                       PRIV_INCLUDE_DIRS "../../main"
                       REQUIRES nh_core esp-zigbee-lib
                       PRIV_REQUIRES esp_timer nvs_flash freertos esp_hw_support)
