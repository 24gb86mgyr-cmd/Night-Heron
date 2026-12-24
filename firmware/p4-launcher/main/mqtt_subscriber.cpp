#include "mqtt_subscriber.h"

#include <string>

#include "esp_log.h"
#include "esp_event.h"
#include "mqtt_client.h"

namespace nh {

static const char *TAG = "nh-mqtt";

MqttSubscriber::MqttSubscriber(StatusCallback callback) : callback_(callback) {}

void MqttSubscriber::start() {
    esp_mqtt_client_config_t config = {};
    config.broker.address.uri = CONFIG_NH_MQTT_URI;
    config.credentials.username = CONFIG_NH_MQTT_USERNAME;
    config.credentials.authentication.password = CONFIG_NH_MQTT_PASSWORD;
    config.session.keepalive = 30;
    config.network.disable_auto_reconnect = false;

    esp_mqtt_client_handle_t client = esp_mqtt_client_init(&config);
    esp_mqtt_client_register_event(client, MQTT_EVENT_ANY, [](void *handler_args, esp_event_base_t, int32_t event_id, void *event_data) {
        auto *subscriber = static_cast<MqttSubscriber *>(handler_args);
        if (!subscriber) return;
        if (event_id == MQTT_EVENT_CONNECTED) {
            esp_mqtt_event_handle_t event = static_cast<esp_mqtt_event_handle_t>(event_data);
            esp_mqtt_client_handle_t mqtt = event->client;
            esp_mqtt_client_subscribe(mqtt, "night-heron/nexus/watchtower", 1);
            esp_mqtt_client_subscribe(mqtt, "night-heron/sentinel/status", 1);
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
                    if (subscriber->have_watchtower_) subscriber->callback_(subscriber->watchtower_);
                } else {
                    subscriber->aggregate_ = snapshot;
                    subscriber->have_aggregate_ = !snapshot.schema.empty();
                    if (!subscriber->have_watchtower_ && subscriber->have_aggregate_) {
                        subscriber->callback_(subscriber->aggregate_);
                    }
                }
            }
        } else if (event_id == MQTT_EVENT_ERROR) {
            ESP_LOGW(TAG, "MQTT unavailable");
        }
    }, this);
    esp_mqtt_client_start(client);
}

}  // namespace nh
