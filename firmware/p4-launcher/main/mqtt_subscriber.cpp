#include "mqtt_subscriber.h"

#include <cstring>
#include <string>

#include "esp_log.h"
#include "esp_event.h"
#include "esp_crt_bundle.h"
#include "mqtt_client.h"

namespace nh {

static const char *TAG = "nh-mqtt";

MqttSubscriber::MqttSubscriber(StatusCallback callback) : callback_(callback) {}

void MqttSubscriber::start() {
    if (std::strncmp(CONFIG_NH_MQTT_URI, "mqtts://", sizeof("mqtts://") - 1) != 0) {
        ESP_LOGE(TAG, "MQTT requires a verified mqtts:// broker URI");
        return;
    }

    esp_mqtt_client_config_t config = {};
    config.broker.address.uri = CONFIG_NH_MQTT_URI;
    config.broker.verification.crt_bundle_attach = esp_crt_bundle_attach;
    config.broker.verification.skip_cert_common_name_check = false;
    config.credentials.username = CONFIG_NH_MQTT_USERNAME;
    config.credentials.authentication.password = CONFIG_NH_MQTT_PASSWORD;
    config.credentials.client_id = CONFIG_NH_MQTT_DEVICE_ID;
    config.session.keepalive = 30;
    config.network.disable_auto_reconnect = false;

    esp_mqtt_client_handle_t client = esp_mqtt_client_init(&config);
    if (!client) {
        ESP_LOGE(TAG, "MQTT client unavailable");
        return;
    }
    esp_err_t registered = esp_mqtt_client_register_event(client, MQTT_EVENT_ANY, [](void *handler_args, esp_event_base_t, int32_t event_id, void *event_data) {
        auto *subscriber = static_cast<MqttSubscriber *>(handler_args);
        if (!subscriber) return;
        if (event_id == MQTT_EVENT_CONNECTED) {
            esp_mqtt_event_handle_t event = static_cast<esp_mqtt_event_handle_t>(event_data);
            esp_mqtt_client_handle_t mqtt = event->client;
            if (subscriber->have_watchtower_) {
                subscriber->watchtower_.mqtt_connected = true;
                subscriber->watchtower_.watchtower_current = false;
                subscriber->watchtower_.sentinel_current = false;
                subscriber->callback_(subscriber->watchtower_);
            } else if (subscriber->have_aggregate_) {
                subscriber->aggregate_.mqtt_connected = true;
                subscriber->aggregate_.sentinel_current = false;
                subscriber->callback_(subscriber->aggregate_);
            } else {
                StatusSnapshot transport;
                transport.mqtt_connected = true;
                subscriber->callback_(transport);
            }
            const int watchtower_sub = esp_mqtt_client_subscribe(
                mqtt, "night-heron/nexus/watchtower", 1);
            const int sentinel_sub = esp_mqtt_client_subscribe(
                mqtt, "night-heron/sentinel/status", 1);
            if (watchtower_sub < 0 || sentinel_sub < 0) {
                ESP_LOGW(TAG, "MQTT exact subscription rejected");
            }
        } else if (event_id == MQTT_EVENT_DISCONNECTED) {
            if (subscriber->have_watchtower_) {
                subscriber->watchtower_.mqtt_connected = false;
                subscriber->watchtower_.watchtower_current = false;
                subscriber->watchtower_.sentinel_current = false;
                subscriber->callback_(subscriber->watchtower_);
            } else if (subscriber->have_aggregate_) {
                subscriber->aggregate_.mqtt_connected = false;
                subscriber->aggregate_.sentinel_current = false;
                subscriber->callback_(subscriber->aggregate_);
            } else {
                StatusSnapshot transport;
                subscriber->callback_(transport);
            }
        } else if (event_id == MQTT_EVENT_DATA) {
            auto *event = static_cast<esp_mqtt_event_handle_t>(event_data);
            if (!event->topic || event->topic_len < 0) return;
            std::string topic(event->topic, event->topic_len);
            if (topic == "night-heron/nexus/watchtower" ||
                topic == "night-heron/sentinel/status") {
                StatusSnapshot snapshot = parse_status_payload(event->data, event->data_len);
                if (topic == "night-heron/nexus/watchtower") {
                    subscriber->watchtower_ = snapshot;
                    subscriber->have_watchtower_ = !snapshot.schema.empty();
                    if (subscriber->have_watchtower_) {
                        subscriber->watchtower_.mqtt_connected = true;
                        subscriber->watchtower_.watchtower_current = true;
                        subscriber->watchtower_.sentinel_current =
                            subscriber->watchtower_.nodes.find("sentinel") != subscriber->watchtower_.nodes.end();
                        subscriber->callback_(subscriber->watchtower_);
                    }
                } else {
                    subscriber->aggregate_ = snapshot;
                    subscriber->have_aggregate_ = !snapshot.schema.empty();
                    subscriber->aggregate_.mqtt_connected = true;
                    subscriber->aggregate_.sentinel_current =
                        subscriber->aggregate_.nodes.find("sentinel") != subscriber->aggregate_.nodes.end();
                    if (!subscriber->have_watchtower_ && subscriber->have_aggregate_) {
                        subscriber->callback_(subscriber->aggregate_);
                    }
                }
            }
        } else if (event_id == MQTT_EVENT_ERROR) {
            ESP_LOGW(TAG, "MQTT unavailable");
        }
    }, this);
    if (registered != ESP_OK) {
        ESP_LOGE(TAG, "MQTT event registration failed");
        esp_mqtt_client_destroy(client);
        return;
    }
    esp_err_t started = esp_mqtt_client_start(client);
    if (started != ESP_OK) {
        ESP_LOGE(TAG, "MQTT start failed");
        esp_mqtt_client_destroy(client);
    }
}

}  // namespace nh
