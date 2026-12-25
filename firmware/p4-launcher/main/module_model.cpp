#include "module_model.h"

namespace nh {

const std::array<ModuleDefinition, 12> module_catalog{{
    {"NEXUS", ModulePortState::Partial},
    {"SENTINEL", ModulePortState::Partial},
    {"MESH", ModulePortState::Partial},
    {"TERMINAL", ModulePortState::Partial},
    {"FILES", ModulePortState::NotYetPorted},
    {"4CAST", ModulePortState::NotYetPorted},
    {"PULSE", ModulePortState::Partial},
    {"TEXT", ModulePortState::NotYetPorted},
    {"NETWORK", ModulePortState::Partial},
    {"VISION", ModulePortState::Blocked},
    {"LAB", ModulePortState::Partial},
    {"SYSTEM", ModulePortState::Partial},
}};

const char *module_port_label(ModulePortState state) {
    switch (state) {
        case ModulePortState::Implemented: return "IMPLEMENTED";
        case ModulePortState::Partial: return "PARTIAL";
        case ModulePortState::Blocked: return "BLOCKED";
        case ModulePortState::NotYetPorted: return "NOT YET PORTED";
    }
    return "UNKNOWN";
}

std::array<ModuleRuntimeState, 12> derive_module_states(const StatusSnapshot &snapshot) {
    std::array<ModuleRuntimeState, 12> result;

    Freshness sentinel_freshness = Freshness::Unavailable;
    bool aggregate_only = false;
    bool sentinel_node_present = false;
    bool mesh_tcp_present = false;
    auto sentinel = snapshot.nodes.find("sentinel");
    if (sentinel != snapshot.nodes.end()) {
        sentinel_node_present = true;
        auto mesh_tcp = sentinel->second.channels.find("mesh_tcp");
        if (mesh_tcp != sentinel->second.channels.end()) {
            mesh_tcp_present = true;
            sentinel_freshness = mesh_tcp->second.freshness;
        }
        if (!mesh_tcp_present &&
            sentinel->second.channels.find("aggregate") != sentinel->second.channels.end()) {
            aggregate_only = true;
        }
    }

    for (size_t i = 0; i < module_catalog.size(); ++i) {
        result[i].name = module_catalog[i].name;
        result[i].port_state = module_catalog[i].port_state;
        result[i].detail = "READ ONLY";
    }

    if (!snapshot.watchtower_current && snapshot.watchtower_received) {
        if (snapshot.nexus_service_reported && snapshot.nexus_service_health_reported) {
            result[0].detail = snapshot.nexus_service_ok
                ? (snapshot.mqtt_connected ? "BROKER UP; LAST NEXUS STATUS OK" : "BROKER OFFLINE; LAST NEXUS STATUS OK")
                : (snapshot.mqtt_connected ? "BROKER UP; LAST NEXUS STATUS DEGRADED" : "BROKER OFFLINE; LAST NEXUS STATUS DEGRADED");
        } else {
            result[0].detail = snapshot.mqtt_connected
                ? "BROKER UP; LAST WATCHTOWER STATUS UNKNOWN"
                : "BROKER OFFLINE; LAST WATCHTOWER STATUS UNKNOWN";
        }
    } else if (!snapshot.watchtower_current) {
        result[0].detail = snapshot.mqtt_connected
            ? "BROKER UP; WATCHTOWER NOT RECEIVED"
            : "BROKER MQTT DISCONNECTED";
    } else if (!snapshot.nexus_service_reported) {
        result[0].detail = "WATCHTOWER RECEIVED; SERVICE ID UNKNOWN";
    } else if (!snapshot.nexus_service_health_reported) {
        result[0].detail = "NEXUS SERVICE HEALTH NOT REPORTED";
    } else {
        result[0].detail = snapshot.nexus_service_ok
            ? "NEXUS SERVICE REPORTS OK"
            : "NEXUS SERVICE REPORTS DEGRADED";
    }

    const char *sentinel_detail = nullptr;
    if (sentinel_freshness == Freshness::Fresh) {
        sentinel_detail = "SENTINEL MESH TCP FRESH";
    } else if (sentinel_freshness == Freshness::Stale) {
        sentinel_detail = "SENTINEL MESH TCP STALE";
    } else if (sentinel_freshness == Freshness::ClockUncertain) {
        sentinel_detail = "SENTINEL MESH TCP CLOCK UNCERTAIN";
    } else if (aggregate_only) {
        sentinel_detail = "AGGREGATE ONLY; FRESHNESS UNKNOWN";
    } else {
        sentinel_detail = sentinel_node_present
            ? "SENTINEL CHANNEL UNAVAILABLE"
            : "NO SENTINEL OBSERVATION";
    }
    result[1].detail = !snapshot.sentinel_current && sentinel_node_present
        ? std::string("LAST WATCHTOWER: ") + sentinel_detail
        : sentinel_detail;

    const char *mesh_detail = sentinel_freshness == Freshness::Fresh
        ? "REMOTE SENTINEL STATUS ONLY"
        : "NO VERIFIED P4 MESH RADIO";
    result[2].detail = !snapshot.sentinel_current && mesh_tcp_present
        ? std::string("LAST ") + mesh_detail
        : mesh_detail;
    result[3].detail = "NO COMMAND SHELL PORT";
    result[4].detail = "NO P4 FILES PATH";
    result[5].detail = "NO 4CAST CLIENT PORT";
    result[6].detail = "NO P4 WATCH WRITES";
    result[7].detail = "NO TEXT COMMAND PORT";
    result[8].detail = snapshot.mqtt_connected ? "MQTT LINK UP; WI-FI NOT PROBED" : "WI-FI NOT VERIFIED";
    result[9].detail = "CAMERA/BSP NOT SELECTED";
    result[10].detail = "STATUS CONTRACT ONLY";
    result[11].detail = "P4 STATUS VIEW";

    return result;
}

}  // namespace nh
