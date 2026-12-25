#include <sstream>
#include <iomanip>

#include "launcher_ui.h"
#include "module_model.h"

#include "lvgl.h"

namespace nh {

static lv_obj_t *root_label;

void launcher_ui_init() {
    lv_obj_t *screen = lv_scr_act();
    lv_obj_set_style_bg_color(screen, lv_color_hex(0x07140E), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, LV_PART_MAIN);

    root_label = lv_label_create(screen);
    lv_obj_set_style_text_color(root_label, lv_color_hex(0x39FF7A), LV_PART_MAIN);
    lv_label_set_text(root_label, "NIGHT HERON\nSTATUS UNAVAILABLE");
    lv_obj_center(root_label);
}

void launcher_ui_set_status(const StatusSnapshot &snapshot) {
    if (!root_label) return;
    std::ostringstream text;
    text << "NIGHT HERON / SYSTEM\nP4 DISPLAY ENDPOINT\n";
    text << "BROKER MQTT " << (snapshot.mqtt_connected ? "CONNECTED" : "DISCONNECTED") << "\n";
    if (snapshot.watchtower_current) text << "NEXUS (WATCHTOWER) ";
    else if (snapshot.watchtower_received) text << "NEXUS (LAST WATCHTOWER) ";
    else text << "NEXUS (WATCHTOWER) ";
    if (!snapshot.watchtower_received) text << "NOT RECEIVED";
    else if (!snapshot.nexus_service_reported) text << "SERVICE ID UNKNOWN";
    else if (!snapshot.nexus_service_health_reported) text << "HEALTH NOT REPORTED";
    else text << (snapshot.nexus_service_ok ? "OK" : "DEGRADED");
    if (!snapshot.nexus_version.empty()) text << " v" << snapshot.nexus_version;
    text << "\n";
    auto sentinel = snapshot.nodes.find("sentinel");
    if (sentinel == snapshot.nodes.end()) {
        text << "SENTINEL (WATCHTOWER) NOT OBSERVED";
    } else {
        text << (snapshot.sentinel_current
            ? "SENTINEL (WATCHTOWER) "
            : "SENTINEL (LAST WATCHTOWER) ");
        auto mesh_tcp = sentinel->second.channels.find("mesh_tcp");
        if (mesh_tcp != sentinel->second.channels.end()) {
            switch (mesh_tcp->second.freshness) {
                case Freshness::Fresh: text << "MESH TCP FRESH"; break;
                case Freshness::Stale: text << "MESH TCP STALE"; break;
                case Freshness::ClockUncertain: text << "MESH TCP CLOCK UNCERTAIN"; break;
                case Freshness::Unavailable: text << "MESH TCP UNAVAILABLE"; break;
            }
        } else if (sentinel->second.channels.find("aggregate") != sentinel->second.channels.end()) {
            text << "AGGREGATE ONLY; FRESHNESS UNKNOWN";
        } else {
            text << "CHANNEL UNAVAILABLE";
        }
    }
    text << "\n\n";
    auto modules = derive_module_states(snapshot);
    for (const auto &module : modules) {
        text << module.name << " " << module_port_label(module.port_state);
        text << " / " << module.detail << "\n";
    }
    lv_label_set_text(root_label, text.str().c_str());
}

}  // namespace nh
