#include <sstream>
#include <iomanip>

#include "launcher_ui.h"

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
    if (snapshot.schema.empty()) {
        lv_label_set_text(root_label, "NIGHT HERON\nSTATUS UNAVAILABLE");
        return;
    }
    std::ostringstream text;
    text << "NIGHT HERON\n";
    bool stale = false;
    bool observed_channel = false;
    bool aggregate_only = false;
    bool worker_healthy = false;
    for (const auto &[name, worker] : snapshot.workers) {
        if (worker.healthy) worker_healthy = true;
        text << "WORKER " << name << " " << (worker.healthy ? "HEALTHY" : "UNHEALTHY");
        if (worker.phase.find("failed") != std::string::npos) text << " FAILED";
        if (worker.age_s >= 0) text << " " << static_cast<int>(worker.age_s) << "s";
        if (!worker.error.empty()) text << "\nERR " << worker.error;
        text << "\n";
    }
    for (const auto &[name, node] : snapshot.nodes) {
        text << "NODE " << name << " " << node.state << "\n";
        for (const auto &[channel_name, channel] : node.channels) {
            if (channel_name == "aggregate") aggregate_only = true;
            if (channel_name != "mesh_tcp" && channel_name != "aggregate") continue;
            if (channel_name == "mesh_tcp" &&
                (channel.freshness == Freshness::Fresh ||
                 channel.freshness == Freshness::Stale ||
                 channel.freshness == Freshness::ClockUncertain)) observed_channel = true;
            if (channel.freshness == Freshness::Stale ||
                channel.freshness == Freshness::ClockUncertain) stale = true;
            std::string state = "UNAVAILABLE";
            if (channel.freshness == Freshness::Fresh) state = "FRESH";
            if (channel.freshness == Freshness::Stale) state = "STALE";
            if (channel.freshness == Freshness::ClockUncertain) state = "CLOCK UNCERTAIN";
            text << "C5 " << state;
            if (!channel.firmware.empty()) text << " FW " << channel.firmware;
            if (channel.uptime_ms >= 0) text << " UP " << channel.uptime_ms << "ms";
            if (channel.heap >= 0) text << " HEAP " << channel.heap;
            text << "\n";
        }
    }
    if (stale) text << "STATUS STALE";
    else if (observed_channel) text << "STATUS AVAILABLE";
    else if (worker_healthy) text << "STATUS WORKERS HEALTHY";
    else if (aggregate_only) text << "STATUS UNAVAILABLE (AGGREGATE NO FRESHNESS)";
    else text << "STATUS UNAVAILABLE";
    lv_label_set_text(root_label, text.str().c_str());
}

}  // namespace nh
