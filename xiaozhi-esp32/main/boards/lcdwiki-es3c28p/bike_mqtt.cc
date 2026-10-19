#include "bike_mqtt.h"

#include <cstring>
#include <string>
#include <cJSON.h>
#include <esp_log.h>
#include <mqtt_client.h>

#include "bike_ui.h"
#include "sd_logger.h"

#define TAG "BikeMqtt"

BikeMqtt& BikeMqtt::GetInstance() {
    static BikeMqtt instance;
    return instance;
}

void BikeMqtt::Start(const std::string& topic) {
    if (started_) {
        return;
    }
    topic_ = topic;

    esp_mqtt_client_config_t cfg = {};
    cfg.broker.address.uri = "mqtt://broker.emqx.io:1883";
    // Keepalive short enough to notice a hotspot drop quickly.
    cfg.session.keepalive = 15;

    client_ = esp_mqtt_client_init(&cfg);
    if (client_ == nullptr) {
        ESP_LOGE(TAG, "esp_mqtt_client_init failed");
        return;
    }
    esp_mqtt_client_register_event((esp_mqtt_client_handle_t)client_, MQTT_EVENT_ANY,
                                   MqttEventCb, this);
    esp_mqtt_client_start((esp_mqtt_client_handle_t)client_);
    started_ = true;
    ESP_LOGI(TAG, "MQTT starting, command topic: %s", topic_.c_str());
}

void BikeMqtt::Stop() {
    if (!started_) {
        return;
    }
    esp_mqtt_client_stop((esp_mqtt_client_handle_t)client_);
    esp_mqtt_client_destroy((esp_mqtt_client_handle_t)client_);
    client_ = nullptr;
    started_ = false;
    ESP_LOGI(TAG, "MQTT stopped");
}

void BikeMqtt::MqttEventCb(void* handler_args, esp_event_base_t base, int32_t event_id,
                           void* event_data) {
    (void)base;
    auto* self = static_cast<BikeMqtt*>(handler_args);
    auto* event = static_cast<esp_mqtt_event_handle_t>(event_data);
    switch (event_id) {
        case MQTT_EVENT_CONNECTED:
            esp_mqtt_client_subscribe(event->client, self->topic_.c_str(), 1);
            ESP_LOGI(TAG, "Connected, subscribed: %s", self->topic_.c_str());
            break;
        case MQTT_EVENT_DISCONNECTED:
            ESP_LOGW(TAG, "MQTT disconnected, will auto-reconnect");
            break;
        case MQTT_EVENT_DATA:
            self->HandleMessage(event->data, event->data_len);
            break;
        default:
            break;
    }
}

void BikeMqtt::HandleMessage(const char* data, int len) {
    std::string json(data, len);
    cJSON* root = cJSON_Parse(json.c_str());
    if (root == nullptr) {
        ESP_LOGW(TAG, "Invalid JSON: %.*s", len, data);
        return;
    }

    auto string_item = [&](const char* key) -> const char* {
        cJSON* item = cJSON_GetObjectItem(root, key);
        return (item != nullptr && cJSON_IsString(item)) ? item->valuestring : nullptr;
    };

    const char* type = string_item("type");
    auto& ui = BikeUi::GetInstance();
    if (type != nullptr && strcmp(type, "ride") == 0) {
        cJSON* speed = cJSON_GetObjectItem(root, "speed");
        cJSON* odo = cJSON_GetObjectItem(root, "odo");
        if (speed != nullptr && cJSON_IsNumber(speed) && odo != nullptr && cJSON_IsNumber(odo)) {
            cJSON* ele = cJSON_GetObjectItem(root, "ele");
            float altitude = ele != nullptr && cJSON_IsNumber(ele) ? (float)ele->valuedouble : 0.0f;
            ui.OnRideData((int32_t)(speed->valuedouble * 10), (int32_t)(odo->valuedouble * 10),
                          altitude);
        }
        // Persist the track point to the SD card when the phone sends GPS.
        cJSON* lat = cJSON_GetObjectItem(root, "lat");
        cJSON* lon = cJSON_GetObjectItem(root, "lon");
        if (lat != nullptr && cJSON_IsNumber(lat) && lon != nullptr && cJSON_IsNumber(lon)) {
            cJSON* ele = cJSON_GetObjectItem(root, "ele");
            SdLogger::GetInstance().LogPoint(
                lat->valuedouble, lon->valuedouble,
                ele != nullptr && cJSON_IsNumber(ele) ? (float)ele->valuedouble : 0.0f,
                speed != nullptr && cJSON_IsNumber(speed) ? (float)speed->valuedouble : 0.0f,
                ui.RideSeconds());
        }
    } else if (type != nullptr && strcmp(type, "weather") == 0) {
        const char* line1 = string_item("line1");
        const char* line2 = string_item("line2");
        ui.ShowWeatherAlert(line1 != nullptr ? line1 : "天气变化",
                            line2 != nullptr ? line2 : "");
    } else if (type != nullptr && strcmp(type, "notify") == 0) {
        const char* title = string_item("title");
        const char* body = string_item("body");
        ui.ShowNotify(title != nullptr ? title : "通知", body != nullptr ? body : "");
    } else {
        ESP_LOGW(TAG, "Unknown message type");
    }
    cJSON_Delete(root);
}
