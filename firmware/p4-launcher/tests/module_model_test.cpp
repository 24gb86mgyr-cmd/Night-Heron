#include <cassert>
#include <string>

#include "../main/module_model.h"

int main() {
    const char *expected_names[] = {
        "NEXUS", "SENTINEL", "MESH", "TERMINAL", "FILES", "4CAST",
        "PULSE", "TEXT", "NETWORK", "VISION", "LAB", "SYSTEM",
    };
    for (size_t i = 0; i < nh::module_catalog.size(); ++i) {
        assert(std::string(nh::module_catalog[i].name) == expected_names[i]);
    }

    nh::StatusSnapshot snapshot;
    snapshot.mqtt_connected = true;

    auto modules = nh::derive_module_states(snapshot);
    assert(modules.size() == 12);
    assert(std::string(modules[0].name) == "NEXUS");
    assert(modules[0].detail == "BROKER UP; WATCHTOWER NOT RECEIVED");
    assert(std::string(modules[1].name) == "SENTINEL");
    assert(modules[1].detail == "NO SENTINEL OBSERVATION");

    nh::StatusSnapshot service;
    service.mqtt_connected = true;
    service.watchtower_received = true;
    service.watchtower_current = true;
    service.sentinel_current = true;
    service.nexus_service_reported = true;
    service.nexus_service_health_reported = true;
    service.nexus_service_ok = true;
    nh::NodeState sentinel;
    nh::ChannelState tcp;
    tcp.freshness = nh::Freshness::Fresh;
    tcp.transport = "mesh_tcp";
    sentinel.channels["mesh_tcp"] = tcp;
    service.nodes["sentinel"] = sentinel;
    nh::WorkerState snapshot_worker;
    snapshot_worker.healthy = true;
    snapshot_worker.phase = "running";
    service.workers["snapshot"] = snapshot_worker;

    modules = nh::derive_module_states(service);
    assert(modules[0].detail == "NEXUS SERVICE REPORTS OK");
    assert(modules[1].detail == "SENTINEL MESH TCP FRESH");

    service.mqtt_connected = false;
    service.watchtower_current = false;
    service.sentinel_current = false;
    modules = nh::derive_module_states(service);
    assert(modules[0].detail == "BROKER OFFLINE; LAST NEXUS STATUS OK");
    assert(modules[1].detail == "LAST WATCHTOWER: SENTINEL MESH TCP FRESH");

    service.mqtt_connected = true;
    modules = nh::derive_module_states(service);
    assert(modules[0].detail == "BROKER UP; LAST NEXUS STATUS OK");
    assert(modules[1].detail == "LAST WATCHTOWER: SENTINEL MESH TCP FRESH");

    service.mqtt_connected = true;
    service.watchtower_current = true;
    service.sentinel_current = true;
    service.nexus_service_ok = false;
    modules = nh::derive_module_states(service);
    assert(modules[0].detail == "NEXUS SERVICE REPORTS DEGRADED");

    service.nodes["sentinel"].channels.clear();
    service.nodes["sentinel"].channels["aggregate"] = nh::ChannelState{};
    modules = nh::derive_module_states(service);
    assert(modules[1].detail == "AGGREGATE ONLY; FRESHNESS UNKNOWN");

    nh::ChannelState unknown_tcp;
    unknown_tcp.transport = "mesh_tcp";
    service.nodes["sentinel"].channels["mesh_tcp"] = unknown_tcp;
    modules = nh::derive_module_states(service);
    assert(modules[1].detail == "SENTINEL CHANNEL UNAVAILABLE");

    service.mqtt_connected = false;
    service.sentinel_current = false;
    service.nodes["sentinel"].channels["mesh_tcp"].freshness = nh::Freshness::Fresh;
    modules = nh::derive_module_states(service);
    assert(modules[2].detail == "LAST REMOTE SENTINEL STATUS ONLY");
    return 0;
}
