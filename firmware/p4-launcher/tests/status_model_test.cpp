#include <cassert>
#include <fstream>
#include <iterator>
#include <string>

#include "../main/status_model.h"

static std::string read(const char *path) {
    std::ifstream in(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

int main(int argc, char **argv) {
    assert(argc == 2);
    const std::string root = argv[1];

    std::string fresh = read((root + "/watchtower_fresh.json").c_str());
    nh::StatusSnapshot s = nh::parse_status_payload(fresh.data(), fresh.size());
    assert(s.schema == "NH-WATCHTOWER-1");
    assert(s.watchtower_received);
    assert(s.nexus_service_reported);
    assert(s.nexus_service_health_reported);
    assert(s.nexus_service_ok);
    assert(s.nexus_version == "0.3.1");
    assert(s.nodes.count("sentinel") == 1);
    assert(s.nodes.at("sentinel").channels.at("mesh_tcp").freshness == nh::Freshness::Fresh);
    assert(s.nodes.at("sentinel").channels.at("mesh_tcp").firmware == "v7.1.1");
    assert(s.nodes.at("sentinel").channels.at("mesh_tcp").uptime_ms == 123456);
    assert(s.nodes.at("sentinel").channels.at("mesh_tcp").heap == 12345);
    assert(s.workers.at("snapshot").healthy);
    assert(s.workers.at("snapshot").phase == "running");

    std::string stale = read((root + "/watchtower_stale.json").c_str());
    s = nh::parse_status_payload(stale.data(), stale.size());
    assert(s.nodes.at("sentinel").channels.at("mesh_tcp").freshness == nh::Freshness::Stale);

    std::string unavailable = read((root + "/watchtower_unavailable.json").c_str());
    s = nh::parse_status_payload(unavailable.data(), unavailable.size());
    assert(s.nodes.at("sentinel").channels.empty());

    std::string aggregate = read((root + "/status_aggregate.json").c_str());
    s = nh::parse_status_payload(aggregate.data(), aggregate.size());
    assert(s.schema == "NH-STATUS-AGGREGATE-1");
    assert(!s.watchtower_received);
    assert(!s.nexus_service_reported);
    assert(s.nodes.at("sentinel").channels.at("aggregate").firmware == "v7.1.1");
    assert(s.nodes.at("sentinel").channels.at("aggregate").heap == 12345);

    const std::string unknown = R"({"schema":"UNKNOWN","nodes":{}})";
    assert(nh::parse_status_payload(unknown.data(), unknown.size()).schema.empty());

    const std::string malformed = "{";
    assert(nh::parse_status_payload(malformed.data(), malformed.size()).schema.empty());

    nh::StatusSnapshot tcp_only;
    tcp_only.mqtt_connected = true;
    assert(tcp_only.mqtt_connected);
    assert(!tcp_only.watchtower_received);

    nh::StatusSnapshot watchtower_only = nh::parse_status_payload(fresh.data(), fresh.size());
    watchtower_only.mqtt_connected = true;
    assert(watchtower_only.mqtt_connected);
    assert(watchtower_only.watchtower_received);
    assert(watchtower_only.nexus_service_ok);
    return 0;
}
