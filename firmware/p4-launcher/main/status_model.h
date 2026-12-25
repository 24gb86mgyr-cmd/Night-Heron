#pragma once

#include <stdint.h>
#include <string>
#include <cstddef>
#include <unordered_map>

namespace nh {

enum class Freshness : uint8_t {
    Unavailable,
    Fresh,
    Stale,
    ClockUncertain,
};

struct ChannelState {
    Freshness freshness = Freshness::Unavailable;
    std::string firmware;
    std::string profile;
    std::string transport;
    double age_s = -1.0;
    int64_t heap = -1;
    int64_t uptime_ms = -1;
};

struct NodeState {
    std::string state = "unavailable";
    std::unordered_map<std::string, ChannelState> channels;
};

struct WorkerState {
    std::string phase;
    std::string error;
    bool healthy = false;
    double age_s = -1.0;
};

struct StatusSnapshot {
    std::string schema;
    uint64_t generated_at = 0;
    std::unordered_map<std::string, NodeState> nodes;
    std::unordered_map<std::string, WorkerState> workers;
    bool mqtt_connected = false;
    bool watchtower_received = false;
    bool watchtower_current = false;
    bool sentinel_current = false;
    bool nexus_service_reported = false;
    bool nexus_service_health_reported = false;
    bool nexus_service_ok = false;
    std::string nexus_version;
};

StatusSnapshot parse_status_payload(const char *payload, size_t length);

}  // namespace nh
