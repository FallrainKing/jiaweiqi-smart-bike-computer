#ifndef _BIKE_MQTT_H_
#define _BIKE_MQTT_H_

#include <atomic>
#include <mutex>
#include <string>
#include <esp_event.h>

// MQTT link for the companion phone app (M2).
//
// The app and the device both talk to a public broker (broker.emqx.io).
// The device subscribes to a per-device command topic:
//
//   jiaweiqi/bike/<last-3-mac-bytes>/cmd
// and publishes retained presence on:
//   jiaweiqi/bike/<last-3-mac-bytes>/cmd/status
//
// Message payloads (JSON):
//   {"type":"ride","speed":23.4,"odo":12.3}          GPS ride data from the phone
//   {"type":"weather","line1":"...","line2":"..."}    proactive weather alert (S2)
//   {"type":"notify","title":"...","body":"..."}      agent/external notification (S5)
//   {"type":"nav","active":true,"action":"right","instruction":"右转",
//    "road":"中山路","distance":300,"remain":2400,"dest":"咖啡店"}  S3 guidance
//   {"type":"pet","action":"feed"}                    pet interaction from the phone
class BikeMqtt {
public:
    static BikeMqtt& GetInstance();

    void Start(const std::string& topic, const std::string& name = "");
    void Stop();
    void SetMode(const std::string& mode);
    void PublishPresence();
    bool IsOnline() const { return online_.load(); }
    const std::string& Topic() const { return topic_; }

private:
    BikeMqtt() = default;

    static void MqttEventCb(void* handler_args, esp_event_base_t base, int32_t event_id,
                            void* event_data);
    void HandleMessage(const char* data, int len);
    std::string BuildStatusJson(bool online) const;
    void PublishStatus(bool online, bool retain);

    std::string topic_;
    std::string status_topic_;
    std::string name_;
    std::string mode_ = "home";
    std::string last_will_;
    std::string inbound_payload_;
    void* client_ = nullptr;  // esp_mqtt_client_handle_t
    bool started_ = false;
    std::atomic<bool> online_{false};
    mutable std::mutex mutex_;
};

#endif  // _BIKE_MQTT_H_
