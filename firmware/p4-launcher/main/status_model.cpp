#include "status_model.h"

#include "cJSON.h"

namespace nh {

static Freshness parse_freshness(const cJSON *item) {
    if (!item || !cJSON_IsString(item)) return Freshness::Unavailable;
    std::string value = item->valuestring;
    if (value == "fresh") return Freshness::Fresh;
    if (value == "stale") return Freshness::Stale;
    if (value == "clock_uncertain") return Freshness::ClockUncertain;
    return Freshness::Unavailable;
}

StatusSnapshot parse_status_payload(const char *payload, size_t length) {
    StatusSnapshot snapshot;
    if (!payload || length == 0 || length > 65536) return snapshot;

    std::string json(payload, length);
    cJSON *root = cJSON_ParseWithLength(json.c_str(), json.size());
    if (!root) return snapshot;

    cJSON *schema = cJSON_GetObjectItemCaseSensitive(root, "schema");
    if (!cJSON_IsString(schema) ||
        (std::string(schema->valuestring) != "NH-WATCHTOWER-1" &&
         std::string(schema->valuestring) != "NH-STATUS-AGGREGATE-1")) {
        cJSON_Delete(root);
        return snapshot;
    }
    snapshot.schema = schema->valuestring;
    snapshot.watchtower_received = snapshot.schema == "NH-WATCHTOWER-1";

    if (snapshot.watchtower_received) {
        cJSON *service = cJSON_GetObjectItemCaseSensitive(root, "service");
        cJSON *version = cJSON_GetObjectItemCaseSensitive(root, "version");
        cJSON *ok = cJSON_GetObjectItemCaseSensitive(root, "ok");
        snapshot.nexus_service_reported =
            cJSON_IsString(service) && std::string(service->valuestring) == "nexus";
        if (snapshot.nexus_service_reported && cJSON_IsString(version)) {
            snapshot.nexus_version = version->valuestring;
        }
        if (snapshot.nexus_service_reported && cJSON_IsBool(ok)) {
            snapshot.nexus_service_health_reported = true;
            snapshot.nexus_service_ok = cJSON_IsTrue(ok);
        }
    }

    cJSON *generated = cJSON_GetObjectItemCaseSensitive(root, "generated_at");
    if (cJSON_IsNumber(generated) && generated->valuedouble >= 0) {
        snapshot.generated_at = static_cast<uint64_t>(generated->valuedouble);
    }

    cJSON *nodes = cJSON_GetObjectItemCaseSensitive(root, "nodes");
    if (cJSON_IsObject(nodes)) {
        cJSON *node = nullptr;
        cJSON_ArrayForEach(node, nodes) {
            if (!node || !node->string) continue;
            NodeState node_state;
            cJSON *state = cJSON_GetObjectItemCaseSensitive(node, "state");
            if (cJSON_IsString(state)) node_state.state = state->valuestring;
            cJSON *firmware = cJSON_GetObjectItemCaseSensitive(node, "firmware");
            cJSON *fw = cJSON_GetObjectItemCaseSensitive(node, "fw");
            cJSON *profile = cJSON_GetObjectItemCaseSensitive(node, "profile");
            cJSON *status = cJSON_GetObjectItemCaseSensitive(node, "status");
            if (std::string(snapshot.schema) == "NH-STATUS-AGGREGATE-1") {
                ChannelState aggregate;
                aggregate.transport = "aggregate";
                aggregate.freshness = Freshness::Unavailable;
                if (cJSON_IsString(firmware)) aggregate.firmware = firmware->valuestring;
                else if (cJSON_IsString(fw)) aggregate.firmware = fw->valuestring;
                if (cJSON_IsString(profile)) aggregate.profile = profile->valuestring;
                if (cJSON_IsObject(status)) {
                    cJSON *heap = cJSON_GetObjectItemCaseSensitive(status, "heap");
                    if (cJSON_IsNumber(heap) && heap->valuedouble >= 0) {
                        aggregate.heap = static_cast<int64_t>(heap->valuedouble);
                    }
                }
                node_state.channels["aggregate"] = aggregate;
            }
            cJSON *channels = cJSON_GetObjectItemCaseSensitive(node, "channels");
            if (cJSON_IsObject(channels)) {
                cJSON *channel = nullptr;
                cJSON_ArrayForEach(channel, channels) {
                    if (!channel || !channel->string) continue;
                    ChannelState channel_state;
                    channel_state.transport = channel->string;
                    channel_state.freshness = parse_freshness(
                        cJSON_GetObjectItemCaseSensitive(channel, "freshness"));
                    cJSON *age = cJSON_GetObjectItemCaseSensitive(channel, "age_s");
                    if (cJSON_IsNumber(age) && age->valuedouble >= 0) {
                        channel_state.age_s = age->valuedouble;
                    }
                    cJSON *uptime = cJSON_GetObjectItemCaseSensitive(channel, "device_uptime_ms");
                    if (cJSON_IsNumber(uptime) && uptime->valuedouble >= 0) {
                        channel_state.uptime_ms = static_cast<int64_t>(uptime->valuedouble);
                    }
                    cJSON *data = cJSON_GetObjectItemCaseSensitive(channel, "data");
                    if (cJSON_IsObject(data)) {
                        cJSON *fw = cJSON_GetObjectItemCaseSensitive(data, "firmware");
                        cJSON *profile = cJSON_GetObjectItemCaseSensitive(data, "profile");
                        cJSON *heap = cJSON_GetObjectItemCaseSensitive(data, "heap");
                        if (cJSON_IsString(fw)) channel_state.firmware = fw->valuestring;
                        if (cJSON_IsString(profile)) channel_state.profile = profile->valuestring;
                        if (cJSON_IsNumber(heap) && heap->valuedouble >= 0) {
                            channel_state.heap = static_cast<int64_t>(heap->valuedouble);
                        }
                    }
                    node_state.channels[channel->string] = channel_state;
                }
            }
            snapshot.nodes[node->string] = node_state;
        }
    }

    cJSON *workers = cJSON_GetObjectItemCaseSensitive(root, "workers");
    if (cJSON_IsObject(workers)) {
        cJSON *worker = nullptr;
        cJSON_ArrayForEach(worker, workers) {
            if (!worker || !worker->string) continue;
            WorkerState worker_state;
            cJSON *phase = cJSON_GetObjectItemCaseSensitive(worker, "phase");
            cJSON *healthy = cJSON_GetObjectItemCaseSensitive(worker, "healthy");
            cJSON *age = cJSON_GetObjectItemCaseSensitive(worker, "age_s");
            cJSON *error = cJSON_GetObjectItemCaseSensitive(worker, "error");
            if (cJSON_IsString(phase)) worker_state.phase = phase->valuestring;
            if (cJSON_IsBool(healthy)) worker_state.healthy = cJSON_IsTrue(healthy);
            if (cJSON_IsNumber(age) && age->valuedouble >= 0) worker_state.age_s = age->valuedouble;
            if (cJSON_IsString(error)) worker_state.error = error->valuestring;
            snapshot.workers[worker->string] = worker_state;
        }
    }

    cJSON_Delete(root);
    return snapshot;
}

}  // namespace nh
