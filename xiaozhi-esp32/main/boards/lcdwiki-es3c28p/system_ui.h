#ifndef _SYSTEM_UI_H_
#define _SYSTEM_UI_H_

#include <lvgl.h>

#include <atomic>
#include <cstdint>
#include <string>

class AdcBatteryMonitor;
class Board;
class Display;

// Lightweight on-device system shell for the bike computer.
//
// It owns the touch-first launcher, the settings/link pages, the global
// touch-activity and standby manager, and the mode switching between the
// XiaoZhi chat screen and the bike-computer UI.
class SystemUi {
public:
    enum class Mode {
        Home,
        Chat,
        Bike,
    };

    static SystemUi& GetInstance();

    void Initialize(Board* board, Display* display, AdcBatteryMonitor* battery);

    void ShowHome();
    void ShowChat();
    void ShowBike();

    Mode GetMode() const { return mode_.load(); }
    bool IsScreenOff() const { return screen_off_.load(); }
    void WakeScreen();

    const std::string& MqttTopic() const { return topic_; }
    const std::string& DeviceName() const { return name_; }

private:
    enum class Action : intptr_t {
        OpenChat = 1,
        OpenBike,
        OpenSettings,
        OpenLink,
        BrightnessDown,
        BrightnessUp,
        CycleTimeout,
        SleepNow,
        StartWifiAp,
        ReconnectWifi,
        PublishPresence,
        ChatHome,
        ChatMic,
        ChatBike,
    };

    SystemUi() = default;

    void BuildShell();
    void BuildChatControls();
    void AttachTouchActivity();
    void ShowPageLocked(int page);
    void ShowHomeLocked();
    void ShowChatLocked();
    void ShowBikeLocked();
    void SetMode(Mode mode);
    void SetChatControlsVisible(bool visible);
    void UpdateStatus();
    void UpdateIdle();
    void UpdateNetworkFallback();
    void UpdateBrightnessLabel();
    void UpdateTimeoutLabel();
    void ApplyBrightness(int value, bool persist);
    void CycleTimeout();
    void EnterScreenOff();
    void WakeLocked();
    void StartConfigAp();
    void ReconnectStation();
    void PublishPresence();
    std::string WifiSummary(bool detailed) const;
    std::string TimeoutText() const;

    static void ActionCb(lv_event_t* event);
    static void PageGestureCb(lv_event_t* event);
    static void ChatGestureCb(lv_event_t* event);
    static void TouchEventCb(lv_event_t* event);
    static void TickCb(lv_timer_t* timer);

    Board* board_ = nullptr;
    Display* display_ = nullptr;
    AdcBatteryMonitor* battery_ = nullptr;
    lv_obj_t* xiaozhi_screen_ = nullptr;
    lv_obj_t* page_screens_[3] = {nullptr, nullptr, nullptr};
    lv_obj_t* chat_controls_ = nullptr;
    lv_timer_t* tick_timer_ = nullptr;

    lv_obj_t* battery_home_label_ = nullptr;
    lv_obj_t* battery_settings_label_ = nullptr;
    lv_obj_t* battery_link_label_ = nullptr;
    lv_obj_t* home_wifi_label_ = nullptr;
    lv_obj_t* home_mqtt_label_ = nullptr;
    lv_obj_t* settings_net_label_ = nullptr;
    lv_obj_t* brightness_value_label_ = nullptr;
    lv_obj_t* timeout_value_label_ = nullptr;
    lv_obj_t* link_wifi_label_ = nullptr;
    lv_obj_t* link_mqtt_label_ = nullptr;
    lv_obj_t* link_topic_label_ = nullptr;
    lv_obj_t* page_dots_label_ = nullptr;

    std::atomic<Mode> mode_{Mode::Home};
    std::atomic<bool> screen_off_{false};
    bool dimmed_ = false;
    int current_page_ = 0;
    int brightness_ = 80;
    int timeout_sec_ = 60;
    int tick_phase_ = 0;
    int64_t last_activity_us_ = 0;
    int64_t wifi_down_since_us_ = 0;
    bool auto_ap_tried_ = false;
    bool initialized_ = false;

    std::string device_mac_;
    std::string topic_;
    std::string name_;
};

#endif  // _SYSTEM_UI_H_
