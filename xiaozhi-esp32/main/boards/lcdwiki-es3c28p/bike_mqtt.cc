#include "bike_mqtt.h"

#include <cmath>
#include <cstring>
#include <string>
#include <cJSON.h>
#include <esp_log.h>
#include <mqtt_client.h>

#include "bike_ui.h"
#include "sd_logger.h"
#include "system_ui.h"

#define TAG "BikeMqtt"

BikeMqtt& BikeMqtt::GetInstance() {
    static BikeMqtt instance;
    return instance;
}

void BikeMqtt::Start(const std::string& topic, const std::string& name) {
    if (started_) {
        return;
    }
    topic_ = topic;
    name_ = name;
    status_topic_ = topic + "/status";
    last_will_ = BuildStatusJson(false);

    esp_mqtt_client_config_t cfg = {};
    cfg.broker.address.uri = "mqtt://broker.emqx.io:1883";
    // Keepalive short enough to notice a hotspot drop quickly.
    cfg.session.keepalive = 15;
    // Let the broker mark the bike offline even if the link drops abruptly.
    cfg.session.last_will.topic = status_topic_.c_str();
    cfg.session.last_will.msg = last_will_.c_str();
    cfg.session.last_will.qos = 1;
    cfg.session.last_will.retain = true;

    client_ = esp_mqtt_client_init(&cfg);
    if (client_ == nullptr) {
        ESP_LOGE(TAG, "esp_mqtt_client_init failed");
        return;
    }
    inbound_payload_.clear();
    esp_err_t err = esp_mqtt_client_register_event(
        (esp_mqtt_client_handle_t)client_, MQTT_EVENT_ANY, MqttEventCb, this);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "register MQTT event failed: %s", esp_err_to_name(err));
        esp_mqtt_client_destroy((esp_mqtt_client_handle_t)client_);
        client_ = nullptr;
        return;
    }
    err = esp_mqtt_client_start((esp_mqtt_client_handle_t)client_);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "start MQTT client failed: %s", esp_err_to_name(err));
        esp_mqtt_client_destroy((esp_mqtt_client_handle_t)client_);
        client_ = nullptr;
        return;
    }
    started_ = true;
    ESP_LOGI(TAG, "MQTT starting, command topic: %s", topic_.c_str());
}

void BikeMqtt::Stop() {
    if (!started_) {
        return;
    }
    online_.store(false);
    PublishStatus(false, true);
    inbound_payload_.clear();
    esp_mqtt_client_stop((esp_mqtt_client_handle_t)client_);
    esp_mqtt_client_destroy((esp_mqtt_client_handle_t)client_);
    client_ = nullptr;
    started_ = false;
    ESP_LOGI(TAG, "MQTT stopped");
}

std::string BikeMqtt::BuildStatusJson(bool online) const {
    std::lock_guard<std::mutex> lock(mutex_);
    cJSON* root = cJSON_CreateObject();
    cJSON_AddStringToObject(root, "type", "status");
    cJSON_AddBoolToObject(root, "online", online);
    cJSON_AddStringToObject(root, "mode", mode_.c_str());
    cJSON_AddStringToObject(root, "name", name_.c_str());
    cJSON_AddStringToObject(root, "topic", topic_.c_str());
    char* printed = cJSON_PrintUnformatted(root);
    std::string result = printed != nullptr ? printed : "{}";
    if (printed != nullptr) {
        cJSON_free(printed);
    }
    cJSON_Delete(root);
    return result;
}

void BikeMqtt::PublishStatus(bool online, bool retain) {
    std::string payload = BuildStatusJson(online);
    std::string status_topic;
    void* client = nullptr;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        status_topic = status_topic_;
        client = client_;
    }
    if (client != nullptr && !status_topic.empty()) {
        esp_mqtt_client_publish((esp_mqtt_client_handle_t)client, status_topic.c_str(),
                                payload.c_str(), 0, 1, retain ? 1 : 0);
    }
}

void BikeMqtt::SetMode(const std::string& mode) {
    if (mode != "home" && mode != "chat" && mode != "bike") {
        return;
    }
    {
        std::lock_guard<std::mutex> lock(mutex_);
        mode_ = mode;
    }
    if (online_.load()) {
        PublishStatus(true, true);
    }
}

void BikeMqtt::PublishPresence() {
    if (online_.load()) {
        PublishStatus(true, true);
    }
}

void BikeMqtt::MqttEventCb(void* handler_args, esp_event_base_t base, int32_t event_id,
                           void* event_data) {
    (void)base;
    auto* self = static_cast<BikeMqtt*>(handler_args);
    auto* event = static_cast<esp_mqtt_event_handle_t>(event_data);
    switch (event_id) {
        case MQTT_EVENT_CONNECTED: {
            self->inbound_payload_.clear();
            self->online_.store(true);
            int msg_id = esp_mqtt_client_subscribe(event->client, self->topic_.c_str(), 1);
            self->PublishStatus(true, true);
            if (msg_id < 0) {
                ESP_LOGE(TAG, "Subscribe failed: %s", self->topic_.c_str());
            } else {
                ESP_LOGI(TAG, "Connected, subscribe msg_id=%d: %s, status: %s", msg_id,
                         self->topic_.c_str(), self->status_topic_.c_str());
            }
            break;
        }
        case MQTT_EVENT_DISCONNECTED:
            self->inbound_payload_.clear();
            self->online_.store(false);
            ESP_LOGW(TAG, "MQTT disconnected, will auto-reconnect");
            break;
        case MQTT_EVENT_DATA: {
            if (event->data == nullptr || event->data_len <= 0) {
                break;
            }
            constexpr size_t kMaxPayload = 8192;
            if (event->current_data_offset == 0) {
                self->inbound_payload_.clear();
            }
            if (self->inbound_payload_.size() + (size_t)event->data_len > kMaxPayload) {
                ESP_LOGW(TAG, "MQTT payload exceeds %u bytes, dropped", (unsigned)kMaxPayload);
                self->inbound_payload_.clear();
                break;
            }
            self->inbound_payload_.append(event->data, (size_t)event->data_len);
            int total_len = event->total_data_len > 0 ? event->total_data_len : event->data_len;
            if (event->current_data_offset + event->data_len < total_len) {
                break;
            }
            self->HandleMessage(self->inbound_payload_.data(),
                                (int)self->inbound_payload_.size());
            self->inbound_payload_.clear();
            break;
        }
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
    if (type != nullptr && strcmp(type, "mode") == 0) {
        const char* mode = string_item("mode");
        if (mode != nullptr && strcmp(mode, "chat") == 0) {
            SystemUi::GetInstance().ShowChat();
        } else if (mode != nullptr && strcmp(mode, "bike") == 0) {
            SystemUi::GetInstance().ShowBike();
        } else if (mode != nullptr && strcmp(mode, "home") == 0) {
            SystemUi::GetInstance().ShowHome();
        }
    } else if (type != nullptr && strcmp(type, "ride") == 0) {
        cJSON* speed = cJSON_GetObjectItem(root, "speed");
        cJSON* odo = cJSON_GetObjectItem(root, "odo");
        cJSON* odo_m = cJSON_GetObjectItem(root, "odo_m");
        bool have_odo = (odo != nullptr && cJSON_IsNumber(odo)) ||
                        (odo_m != nullptr && cJSON_IsNumber(odo_m));
        if (speed != nullptr && cJSON_IsNumber(speed) && have_odo) {
            cJSON* ele = cJSON_GetObjectItem(root, "ele");
            float altitude = ele != nullptr && cJSON_IsNumber(ele)
                                 ? (float)ele->valuedouble
                                 : NAN;
            // New clients send metre-resolution odo_m. Keep accepting the old
            // kilometre field for backward compatibility.
            int32_t session_m = (odo_m != nullptr && cJSON_IsNumber(odo_m))
                                    ? (int32_t)odo_m->valuedouble
                                    : (int32_t)(odo->valuedouble * 1000.0);
            ui.OnRideData((int32_t)(speed->valuedouble * 10), session_m, altitude);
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
        cJSON* desc = cJSON_GetObjectItem(root, "desc");
        cJSON* temp = cJSON_GetObjectItem(root, "temp");
        cJSON* wind = cJSON_GetObjectItem(root, "wind");
        cJSON* precip = cJSON_GetObjectItem(root, "precip");
        cJSON* severe = cJSON_GetObjectItem(root, "severe");
        cJSON* alert = cJSON_GetObjectItem(root, "alert");
        const char* line1 = string_item("line1");
        const char* line2 = string_item("line2");
        bool severe_value = severe != nullptr && cJSON_IsTrue(severe);
        if (desc != nullptr || temp != nullptr) {
            bool alert_value = alert != nullptr ? cJSON_IsTrue(alert) : severe_value;
            ui.UpdateWeather(
                (desc != nullptr && cJSON_IsString(desc)) ? desc->valuestring : "天气",
                (temp != nullptr && cJSON_IsNumber(temp)) ? (int)temp->valuedouble : 0,
                (wind != nullptr && cJSON_IsNumber(wind)) ? (int)wind->valuedouble : 0,
                (precip != nullptr && cJSON_IsNumber(precip)) ? (int)precip->valuedouble : 0,
                severe_value, alert_value, line1, line2);
        } else {
            // Older app versions only sent alert text; keep them working.
            ui.ShowWeatherAlert(line1 != nullptr ? line1 : "天气变化",
                                line2 != nullptr ? line2 : "");
        }
    } else if (type != nullptr && strcmp(type, "notify") == 0) {
        const char* title = string_item("title");
        const char* body = string_item("body");
        ui.ShowNotify(title != nullptr ? title : "通知", body != nullptr ? body : "");
    } else if (type != nullptr && strcmp(type, "nav") == 0) {
        cJSON* active = cJSON_GetObjectItem(root, "active");
        cJSON* distance = cJSON_GetObjectItem(root, "distance");
        cJSON* remain = cJSON_GetObjectItem(root, "remain");
        bool is_active = active == nullptr || cJSON_IsTrue(active);
        int distance_m = (distance != nullptr && cJSON_IsNumber(distance))
                             ? (int)distance->valuedouble
                             : 0;
        int remain_m = (remain != nullptr && cJSON_IsNumber(remain))
                           ? (int)remain->valuedouble
                           : 0;
        const char* action = string_item("action");
        const char* instruction = string_item("instruction");
        const char* road = string_item("road");
        const char* dest = string_item("dest");
        ui.OnNavData(is_active, action, instruction, road, distance_m, remain_m, dest);
    } else if (type != nullptr && strcmp(type, "pet") == 0) {
        const char* action = string_item("action");
        ui.OnPetAction(action != nullptr ? action : "poke");
    } else {
        ESP_LOGW(TAG, "Unknown message type");
    }
    cJSON_Delete(root);
}
