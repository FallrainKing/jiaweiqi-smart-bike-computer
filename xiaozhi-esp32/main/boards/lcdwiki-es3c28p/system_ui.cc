#include "system_ui.h"

#include <cstdio>
#include <cstring>

#include <esp_log.h>
#include <esp_mac.h>
#include <esp_timer.h>

#include "application.h"
#include "adc_battery_monitor.h"
#include "backlight.h"
#include "bike_mqtt.h"
#include "bike_ui.h"
#include "board.h"
#include "display/display.h"
#include "settings.h"
#include "wifi_manager.h"

LV_FONT_DECLARE(noto_sc_20);
LV_FONT_DECLARE(lv_font_montserrat_14);

#define TAG "SystemUi"

namespace {

constexpr uint32_t kBg = 0x090D12;
constexpr uint32_t kCard = 0x151C26;
constexpr uint32_t kCardPressed = 0x223149;
constexpr uint32_t kAccent = 0x4C8DFF;
constexpr uint32_t kGreen = 0x34C77B;
constexpr uint32_t kAmber = 0xF5B94A;
constexpr uint32_t kWhite = 0xF2F5FA;
constexpr uint32_t kSecondary = 0x93A1B5;
constexpr uint32_t kLine = 0x283344;
constexpr int kWidth = 240;
constexpr int kHeight = 320;
constexpr int kDimBrightness = 12;
constexpr int kAutoOffGraceSec = 10;

const lv_font_t* kCn = &noto_sc_20;
const lv_font_t* kAscii = &lv_font_montserrat_14;

lv_obj_t* MakeScreen() {
    lv_obj_t* screen = lv_obj_create(nullptr);
    lv_obj_remove_style_all(screen);
    lv_obj_set_size(screen, kWidth, kHeight);
    lv_obj_set_style_bg_color(screen, lv_color_hex(kBg), 0);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);
    lv_obj_clear_flag(screen, LV_OBJ_FLAG_SCROLLABLE);
    return screen;
}

lv_obj_t* MakeLabel(lv_obj_t* parent, const char* text, const lv_font_t* font, uint32_t color,
                    int x, int y) {
    lv_obj_t* label = lv_label_create(parent);
    lv_label_set_text(label, text);
    lv_obj_set_style_text_font(label, font, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(color), 0);
    lv_obj_set_pos(label, x, y);
    return label;
}

lv_obj_t* MakeCard(lv_obj_t* parent, int x, int y, int w, int h) {
    lv_obj_t* card = lv_obj_create(parent);
    lv_obj_remove_style_all(card);
    lv_obj_set_pos(card, x, y);
    lv_obj_set_size(card, w, h);
    lv_obj_set_style_bg_color(card, lv_color_hex(kCard), 0);
    lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(card, 12, 0);
    lv_obj_set_style_border_width(card, 1, 0);
    lv_obj_set_style_border_color(card, lv_color_hex(kLine), 0);
    lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);
    return card;
}

lv_obj_t* MakeButton(lv_obj_t* parent, int x, int y, int w, int h, const char* title,
                     const char* subtitle, lv_event_cb_t cb, void* user_data) {
    lv_obj_t* button = lv_button_create(parent);
    lv_obj_remove_style_all(button);
    lv_obj_set_pos(button, x, y);
    lv_obj_set_size(button, w, h);
    lv_obj_set_style_radius(button, 12, 0);
    lv_obj_set_style_bg_color(button, lv_color_hex(kCard), 0);
    lv_obj_set_style_bg_opa(button, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(button, lv_color_hex(kCardPressed), LV_STATE_PRESSED);
    lv_obj_set_style_border_width(button, 1, 0);
    lv_obj_set_style_border_color(button, lv_color_hex(kLine), 0);
    lv_obj_set_style_pad_all(button, 0, 0);
    lv_obj_clear_flag(button, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t* title_label = MakeLabel(button, title, kCn, kWhite, 0, 0);
    if (subtitle != nullptr && subtitle[0] != '\0') {
        lv_obj_align(title_label, LV_ALIGN_LEFT_MID, 10, -11);
        lv_obj_t* subtitle_label = MakeLabel(button, subtitle, kCn, kSecondary, 0, 0);
        lv_obj_align(subtitle_label, LV_ALIGN_LEFT_MID, 10, 11);
    } else {
        lv_obj_align(title_label, LV_ALIGN_CENTER, 0, 0);
    }

    if (cb != nullptr) {
        lv_obj_add_event_cb(button, cb, LV_EVENT_CLICKED, user_data);
    }
    return button;
}

void MakeHeader(lv_obj_t* screen, const char* title, lv_obj_t** battery_out,
                lv_event_cb_t power_cb, void* power_data) {
    MakeLabel(screen, title, kCn, kWhite, 8, 3);
    lv_obj_t* battery = MakeLabel(screen, "--%", kCn, kSecondary, 0, 0);
    lv_obj_align(battery, LV_ALIGN_TOP_RIGHT, -58, 3);
    if (battery_out != nullptr) {
        *battery_out = battery;
    }
    if (power_cb != nullptr) {
        MakeButton(screen, 188, 2, 46, 24, "关屏", nullptr, power_cb, power_data);
    }
}

void MakeFooter(lv_obj_t* screen, int page_index) {
    MakeLabel(screen, "滑动切页 · Hi ESP", kCn, kSecondary, 8, 296);
    char index[8];
    snprintf(index, sizeof(index), "%d/3", page_index + 1);
    lv_obj_t* page = MakeLabel(screen, index, kAscii, kSecondary, 0, 0);
    lv_obj_align(page, LV_ALIGN_BOTTOM_RIGHT, -10, -3);
}

void AddEventToTree(lv_obj_t* obj, lv_event_cb_t cb, void* user_data, lv_event_code_t code) {
    if (obj == nullptr) {
        return;
    }
    lv_obj_add_event_cb(obj, cb, code, user_data);
    uint32_t count = lv_obj_get_child_count(obj);
    for (uint32_t i = 0; i < count; ++i) {
        AddEventToTree(lv_obj_get_child(obj, i), cb, user_data, code);
    }
}

}  // namespace

SystemUi& SystemUi::GetInstance() {
    static SystemUi instance;
    return instance;
}

void SystemUi::Initialize(Board* board, Display* display, AdcBatteryMonitor* battery) {
    if (initialized_ || board == nullptr || display == nullptr) {
        return;
    }
    board_ = board;
    display_ = display;
    battery_ = battery;

    uint8_t mac[6] = {0};
    esp_read_mac(mac, ESP_MAC_WIFI_STA);
    char topic[64];
    snprintf(topic, sizeof(topic), "jiaweiqi/bike/%02x%02x%02x/cmd", mac[3], mac[4], mac[5]);
    char name[40];
    snprintf(name, sizeof(name), "Jiaweiqi-%02X%02X%02X", mac[3], mac[4], mac[5]);
    topic_ = topic;
    name_ = name;
    device_mac_.assign(name + 9);

    Settings settings("display");
    brightness_ = settings.GetInt("brightness", 80);
    if (brightness_ < 5) {
        brightness_ = 5;
    } else if (brightness_ > 100) {
        brightness_ = 100;
    }
    timeout_sec_ = settings.GetInt("screen_timeout_sec", 60);
    if (timeout_sec_ != 0 && timeout_sec_ != 30 && timeout_sec_ != 60 && timeout_sec_ != 120 &&
        timeout_sec_ != 300) {
        timeout_sec_ = 60;
    }
    last_activity_us_ = esp_timer_get_time();

    {
        DisplayLockGuard guard(display_);
        xiaozhi_screen_ = lv_screen_active();
        BuildShell();
        BuildChatControls();
        AttachTouchActivity();
        tick_timer_ = lv_timer_create(TickCb, 100, this);
        ShowHomeLocked();
    }

    initialized_ = true;
    ApplyBrightness(brightness_, false);
    BikeUi::GetInstance().SetChatRequestCallback([]() { SystemUi::GetInstance().ShowChat(); });
    BikeUi::GetInstance().SetHomeRequestCallback([]() { SystemUi::GetInstance().ShowHome(); });
    Application::GetInstance().SetWakeWordDetectedHandler([]() {
        auto& ui = SystemUi::GetInstance();
        ui.WakeScreen();
        ui.ShowChat();
    });
    BikeMqtt::GetInstance().Start(topic_, name_);
    SetMode(Mode::Home);
    ESP_LOGI(TAG, "system shell ready");
}

void SystemUi::BuildShell() {
    // Page 0: application launcher.
    lv_obj_t* home = MakeScreen();
    page_screens_[0] = home;
    MakeHeader(home, "贾维骑系统", &battery_home_label_, ActionCb,
               reinterpret_cast<void*>(static_cast<intptr_t>(Action::SleepNow)));
    home_wifi_label_ = MakeLabel(home, "Wi-Fi --", kCn, kSecondary, 8, 28);
    lv_obj_add_flag(home_wifi_label_, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_ext_click_area(home_wifi_label_, 10);
    lv_obj_add_event_cb(home_wifi_label_, ActionCb, LV_EVENT_CLICKED,
                        reinterpret_cast<void*>(static_cast<intptr_t>(Action::StartWifiAp)));
    home_mqtt_label_ = MakeLabel(home, "MQTT --", kCn, kSecondary, 0, 0);
    lv_obj_align(home_mqtt_label_, LV_ALIGN_TOP_RIGHT, -8, 28);
    lv_obj_add_flag(home_mqtt_label_, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_ext_click_area(home_mqtt_label_, 10);
    lv_obj_add_event_cb(home_mqtt_label_, ActionCb, LV_EVENT_CLICKED,
                        reinterpret_cast<void*>(static_cast<intptr_t>(Action::PublishPresence)));

    MakeButton(home, 8, 54, 224, 56, "聊天助手", "语音对话 / AI 助手", ActionCb,
               reinterpret_cast<void*>(static_cast<intptr_t>(Action::OpenChat)));
    MakeButton(home, 8, 116, 224, 56, "骑行码表", "速度 / 里程 / 宠物", ActionCb,
               reinterpret_cast<void*>(static_cast<intptr_t>(Action::OpenBike)));
    MakeButton(home, 8, 178, 224, 48, "设置", "亮度 / 息屏 / Wi-Fi", ActionCb,
               reinterpret_cast<void*>(static_cast<intptr_t>(Action::OpenSettings)));
    MakeButton(home, 8, 232, 224, 48, "连接手机", "设备名 / MQTT 状态", ActionCb,
               reinterpret_cast<void*>(static_cast<intptr_t>(Action::OpenLink)));
    MakeFooter(home, 0);
    AddEventToTree(home, PageGestureCb, this, LV_EVENT_GESTURE);

    // Page 1: display, standby and network settings.
    lv_obj_t* settings_page = MakeScreen();
    page_screens_[1] = settings_page;
    MakeHeader(settings_page, "设置", &battery_settings_label_, ActionCb,
               reinterpret_cast<void*>(static_cast<intptr_t>(Action::SleepNow)));

    lv_obj_t* brightness_card = MakeCard(settings_page, 8, 34, 224, 64);
    MakeLabel(brightness_card, "屏幕亮度", kCn, kWhite, 10, 6);
    brightness_value_label_ = MakeLabel(brightness_card, "80%", kCn, kAccent, 0, 0);
    lv_obj_align(brightness_value_label_, LV_ALIGN_TOP_RIGHT, -10, 6);
    MakeButton(brightness_card, 10, 34, 48, 26, "-", nullptr, ActionCb,
               reinterpret_cast<void*>(static_cast<intptr_t>(Action::BrightnessDown)));
    MakeButton(brightness_card, 66, 34, 48, 26, "+", nullptr, ActionCb,
               reinterpret_cast<void*>(static_cast<intptr_t>(Action::BrightnessUp)));

    lv_obj_t* timeout_card = MakeCard(settings_page, 8, 104, 224, 56);
    MakeLabel(timeout_card, "自动息屏", kCn, kWhite, 10, 6);
    timeout_value_label_ = MakeLabel(timeout_card, "1分钟", kCn, kAccent, 10, 29);
    MakeButton(timeout_card, 158, 12, 56, 32, "切换", nullptr, ActionCb,
               reinterpret_cast<void*>(static_cast<intptr_t>(Action::CycleTimeout)));

    MakeButton(settings_page, 8, 166, 224, 34, "立即息屏", nullptr, ActionCb,
               reinterpret_cast<void*>(static_cast<intptr_t>(Action::SleepNow)));
    MakeButton(settings_page, 8, 206, 224, 34, "打开 Wi-Fi 配网热点", nullptr, ActionCb,
               reinterpret_cast<void*>(static_cast<intptr_t>(Action::StartWifiAp)));
    MakeButton(settings_page, 8, 246, 224, 34, "重新连接 Wi-Fi", nullptr, ActionCb,
               reinterpret_cast<void*>(static_cast<intptr_t>(Action::ReconnectWifi)));
    settings_net_label_ = MakeLabel(settings_page, "Wi-Fi --", kAscii, kSecondary, 8, 296);
    AddEventToTree(settings_page, PageGestureCb, this, LV_EVENT_GESTURE);

    // Page 2: phone link and MQTT diagnostics.
    lv_obj_t* link_page = MakeScreen();
    page_screens_[2] = link_page;
    MakeHeader(link_page, "连接手机", &battery_link_label_, ActionCb,
               reinterpret_cast<void*>(static_cast<intptr_t>(Action::SleepNow)));

    lv_obj_t* info = MakeCard(link_page, 8, 34, 224, 108);
    MakeLabel(info, name_.c_str(), kAscii, kWhite, 10, 8);
    link_wifi_label_ = MakeLabel(info, "Wi-Fi: --", kCn, kSecondary, 10, 31);
    link_mqtt_label_ = MakeLabel(info, "MQTT: --", kCn, kSecondary, 10, 53);
    link_topic_label_ = MakeLabel(info, topic_.c_str(), kAscii, kSecondary, 10, 76);
    lv_obj_set_width(link_topic_label_, 204);
    lv_label_set_long_mode(link_topic_label_, LV_LABEL_LONG_WRAP);

    MakeButton(link_page, 8, 150, 224, 34, "刷新连接状态", nullptr, ActionCb,
               reinterpret_cast<void*>(static_cast<intptr_t>(Action::PublishPresence)));
    MakeButton(link_page, 8, 190, 224, 34, "重新发布在线状态", nullptr, ActionCb,
               reinterpret_cast<void*>(static_cast<intptr_t>(Action::PublishPresence)));
    MakeButton(link_page, 8, 230, 224, 34, "打开 Wi-Fi 配网热点", nullptr, ActionCb,
               reinterpret_cast<void*>(static_cast<intptr_t>(Action::StartWifiAp)));
    MakeButton(link_page, 8, 270, 224, 26, "重连已保存 Wi-Fi", nullptr, ActionCb,
               reinterpret_cast<void*>(static_cast<intptr_t>(Action::ReconnectWifi)));
    AddEventToTree(link_page, PageGestureCb, this, LV_EVENT_GESTURE);
}

void SystemUi::BuildChatControls() {
    if (xiaozhi_screen_ == nullptr) {
        return;
    }
    // Swiping outside the bottom control bar also switches modes: left to the
    // bike computer, right back to the launcher. The control bar keeps the
    // same gesture so it works even when a child widget captures the touch.
    lv_obj_add_event_cb(xiaozhi_screen_, ChatGestureCb, LV_EVENT_GESTURE, this);
    chat_controls_ = lv_obj_create(xiaozhi_screen_);
    lv_obj_remove_style_all(chat_controls_);
    lv_obj_set_pos(chat_controls_, 0, 266);
    lv_obj_set_size(chat_controls_, kWidth, 54);
    lv_obj_set_style_bg_color(chat_controls_, lv_color_hex(0x0A0D12), 0);
    lv_obj_set_style_bg_opa(chat_controls_, LV_OPA_90, 0);
    lv_obj_set_style_border_width(chat_controls_, 1, 0);
    lv_obj_set_style_border_color(chat_controls_, lv_color_hex(kLine), 0);
    lv_obj_clear_flag(chat_controls_, LV_OBJ_FLAG_SCROLLABLE);

    MakeButton(chat_controls_, 6, 7, 62, 40, "主页", nullptr, ActionCb,
               reinterpret_cast<void*>(static_cast<intptr_t>(Action::ChatHome)));
    MakeButton(chat_controls_, 76, 7, 88, 40, "说话", nullptr, ActionCb,
               reinterpret_cast<void*>(static_cast<intptr_t>(Action::ChatMic)));
    MakeButton(chat_controls_, 172, 7, 62, 40, "码表", nullptr, ActionCb,
               reinterpret_cast<void*>(static_cast<intptr_t>(Action::ChatBike)));
    AddEventToTree(chat_controls_, ChatGestureCb, this, LV_EVENT_GESTURE);
    lv_obj_add_flag(chat_controls_, LV_OBJ_FLAG_HIDDEN);
}

void SystemUi::AttachTouchActivity() {
    if (xiaozhi_screen_ != nullptr) {
        lv_obj_add_event_cb(xiaozhi_screen_, TouchEventCb, LV_EVENT_PRESSED, this);
    }
    for (lv_obj_t* screen : page_screens_) {
        if (screen != nullptr) {
            lv_obj_add_event_cb(screen, TouchEventCb, LV_EVENT_PRESSED, this);
        }
    }
}

void SystemUi::ShowHome() {
    if (!initialized_) {
        return;
    }
    Application::GetInstance().Schedule([]() {
        auto& ui = SystemUi::GetInstance();
        DisplayLockGuard guard(ui.display_);
        ui.ShowHomeLocked();
    });
}

void SystemUi::ShowChat() {
    if (!initialized_) {
        return;
    }
    Application::GetInstance().Schedule([]() {
        auto& ui = SystemUi::GetInstance();
        DisplayLockGuard guard(ui.display_);
        ui.ShowChatLocked();
    });
}

void SystemUi::ShowBike() {
    if (!initialized_) {
        return;
    }
    Application::GetInstance().Schedule([]() {
        auto& ui = SystemUi::GetInstance();
        DisplayLockGuard guard(ui.display_);
        ui.ShowBikeLocked();
    });
}

void SystemUi::ShowPageLocked(int page) {
    if (display_ == nullptr || page < 0 || page > 2 || page_screens_[page] == nullptr) {
        return;
    }
    if (BikeUi::GetInstance().IsActive()) {
        BikeUi::GetInstance().Exit();
    }
    lv_screen_load_anim_t anim =
        page > current_page_ ? LV_SCR_LOAD_ANIM_MOVE_LEFT : LV_SCR_LOAD_ANIM_MOVE_RIGHT;
    if (page == current_page_) {
        lv_screen_load(page_screens_[page]);
    } else {
        lv_screen_load_anim(page_screens_[page], anim, 180, 0, false);
    }
    current_page_ = page;
    SetChatControlsVisible(false);
    SetMode(Mode::Home);
    UpdateStatus();
}

void SystemUi::ShowHomeLocked() {
    ShowPageLocked(0);
}

void SystemUi::ShowChatLocked() {
    if (BikeUi::GetInstance().IsActive()) {
        BikeUi::GetInstance().Exit();
    }
    if (xiaozhi_screen_ != nullptr) {
        lv_screen_load(xiaozhi_screen_);
    }
    SetChatControlsVisible(true);
    SetMode(Mode::Chat);
    UpdateStatus();
}

void SystemUi::ShowBikeLocked() {
    if (display_ == nullptr) {
        return;
    }
    SetChatControlsVisible(false);
    BikeMqtt::GetInstance().Start(topic_, name_);
    BikeUi::GetInstance().Enter(display_, battery_, topic_.c_str());
    SetMode(Mode::Bike);
    UpdateStatus();
}

void SystemUi::SetMode(Mode mode) {
    mode_.store(mode);
    const char* text = "home";
    if (mode == Mode::Chat) {
        text = "chat";
    } else if (mode == Mode::Bike) {
        text = "bike";
    }
    BikeMqtt::GetInstance().SetMode(text);
}

void SystemUi::SetChatControlsVisible(bool visible) {
    if (chat_controls_ == nullptr) {
        return;
    }
    if (visible) {
        lv_obj_clear_flag(chat_controls_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_move_foreground(chat_controls_);
    } else {
        lv_obj_add_flag(chat_controls_, LV_OBJ_FLAG_HIDDEN);
    }
}

void SystemUi::UpdateStatus() {
    int level = 0;
    bool have_battery = battery_ != nullptr;
    if (have_battery) {
        level = battery_->GetBatteryLevel();
    }
    char battery_text[16];
    snprintf(battery_text, sizeof(battery_text), have_battery ? "%d%%" : "--%%", level);
    lv_obj_t* batteries[] = {battery_home_label_, battery_settings_label_, battery_link_label_};
    for (lv_obj_t* label : batteries) {
        if (label != nullptr) {
            lv_label_set_text(label, battery_text);
        }
    }
    auto& wifi = WifiManager::GetInstance();
    const char* wifi_short = "Wi-Fi 断网 · 配网";
    if (wifi.IsConfigMode()) {
        wifi_short = "配网热点已开启";
    } else if (wifi.IsConnected()) {
        wifi_short = "Wi-Fi 已连接";
    }
    if (home_wifi_label_ != nullptr) {
        lv_label_set_text(home_wifi_label_, wifi_short);
    }
    if (settings_net_label_ != nullptr) {
        char net[48];
        if (wifi.IsConnected()) {
            snprintf(net, sizeof(net), "WiFi %s", wifi.GetIpAddress().c_str());
        } else if (wifi.IsConfigMode()) {
            snprintf(net, sizeof(net), "AP %s", wifi.GetApSsid().c_str());
        } else {
            snprintf(net, sizeof(net), "WiFi not connected");
        }
        lv_label_set_text(settings_net_label_, net);
    }
    if (link_wifi_label_ != nullptr) {
        std::string summary = WifiSummary(false);
        lv_label_set_text(link_wifi_label_, summary.c_str());
    }

    bool mqtt_online = BikeMqtt::GetInstance().IsOnline();
    if (home_mqtt_label_ != nullptr) {
        lv_label_set_text(home_mqtt_label_, mqtt_online ? "MQTT 在线" : "MQTT 离线");
    }
    if (link_mqtt_label_ != nullptr) {
        lv_label_set_text(link_mqtt_label_, mqtt_online ? "MQTT: 在线" : "MQTT: 离线");
    }
    if (link_topic_label_ != nullptr) {
        std::string topic = "Topic: " + topic_;
        lv_label_set_text(link_topic_label_, topic.c_str());
    }
    UpdateBrightnessLabel();
    UpdateTimeoutLabel();
}

std::string SystemUi::WifiSummary(bool detailed) const {
    auto& wifi = WifiManager::GetInstance();
    if (wifi.IsConfigMode()) {
        if (!detailed) {
            return "Wi-Fi: 配网热点";
        }
        return "Wi-Fi: 配网 " + wifi.GetApSsid() + " / " + wifi.GetApWebUrl();
    }
    if (wifi.IsConnected()) {
        if (!detailed) {
            return "Wi-Fi: 已连接";
        }
        char rssi[24];
        snprintf(rssi, sizeof(rssi), " RSSI %d", wifi.GetRssi());
        return "Wi-Fi: " + wifi.GetSsid() + " / " + wifi.GetIpAddress() + rssi;
    }
    return "Wi-Fi: 未连接";
}

std::string SystemUi::TimeoutText() const {
    switch (timeout_sec_) {
        case 0:
            return "从不";
        case 30:
            return "30秒";
        case 60:
            return "1分钟";
        case 120:
            return "2分钟";
        case 300:
            return "5分钟";
        default:
            return "1分钟";
    }
}

void SystemUi::UpdateBrightnessLabel() {
    if (brightness_value_label_ == nullptr) {
        return;
    }
    char text[16];
    snprintf(text, sizeof(text), "%d%%", brightness_);
    lv_label_set_text(brightness_value_label_, text);
}

void SystemUi::UpdateTimeoutLabel() {
    if (timeout_value_label_ != nullptr) {
        lv_label_set_text(timeout_value_label_, TimeoutText().c_str());
    }
}

void SystemUi::ApplyBrightness(int value, bool persist) {
    if (value < 5) {
        value = 5;
    } else if (value > 100) {
        value = 100;
    }
    brightness_ = value;
    if (board_ != nullptr) {
        if (auto* backlight = board_->GetBacklight()) {
            backlight->SetBrightness((uint8_t)brightness_, persist);
        }
    }
    if (persist) {
        Settings settings("display", true);
        settings.SetInt("brightness", brightness_);
    }
    UpdateBrightnessLabel();
}

void SystemUi::CycleTimeout() {
    static constexpr int kOptions[] = {0, 30, 60, 120, 300};
    int next = kOptions[0];
    for (size_t i = 0; i < sizeof(kOptions) / sizeof(kOptions[0]); ++i) {
        if (kOptions[i] == timeout_sec_) {
            next = kOptions[(i + 1) % (sizeof(kOptions) / sizeof(kOptions[0]))];
            break;
        }
    }
    timeout_sec_ = next;
    Settings settings("display", true);
    settings.SetInt("screen_timeout_sec", timeout_sec_);
    last_activity_us_ = esp_timer_get_time();
    UpdateTimeoutLabel();
}

void SystemUi::UpdateIdle() {
    if (board_ == nullptr) {
        return;
    }
    int64_t now = esp_timer_get_time();
    lv_indev_t* indev = lv_indev_get_next(nullptr);
    while (indev != nullptr) {
        if (lv_indev_get_state(indev) == LV_INDEV_STATE_PRESSED) {
            if (screen_off_ || dimmed_) {
                WakeLocked();
            } else {
                last_activity_us_ = now;
            }
            break;
        }
        indev = lv_indev_get_next(indev);
    }
    if (timeout_sec_ <= 0 || screen_off_) {
        return;
    }
    int64_t elapsed = (now - last_activity_us_) / 1000000LL;
    if (elapsed >= (int64_t)timeout_sec_ + kAutoOffGraceSec) {
        EnterScreenOff();
    } else if (elapsed >= timeout_sec_ && !dimmed_) {
        dimmed_ = true;
        if (auto* backlight = board_->GetBacklight()) {
            backlight->SetBrightness(kDimBrightness, false);
        }
    }
}

void SystemUi::WakeLocked() {
    last_activity_us_ = esp_timer_get_time();
    screen_off_.store(false);
    dimmed_ = false;
    if (board_ != nullptr) {
        if (auto* backlight = board_->GetBacklight()) {
            backlight->SetBrightness((uint8_t)brightness_, false);
        }
    }
}

void SystemUi::WakeScreen() {
    if (!initialized_) {
        return;
    }
    if (screen_off_ || dimmed_) {
        WakeLocked();
    } else {
        last_activity_us_ = esp_timer_get_time();
    }
}

void SystemUi::EnterScreenOff() {
    screen_off_.store(true);
    dimmed_ = true;
    if (board_ != nullptr) {
        if (auto* backlight = board_->GetBacklight()) {
            backlight->SetBrightness(0, false);
        }
    }
}

void SystemUi::StartConfigAp() {
    auto& wifi = WifiManager::GetInstance();
    wifi.StartConfigAp();
    wifi_down_since_us_ = 0;
    auto_ap_tried_ = true;
    WakeLocked();
    UpdateStatus();
}

void SystemUi::ReconnectStation() {
    auto& wifi = WifiManager::GetInstance();
    wifi.StopConfigAp();
    wifi.StartStation();
    wifi_down_since_us_ = esp_timer_get_time();
    auto_ap_tried_ = false;
    WakeLocked();
    UpdateStatus();
}

void SystemUi::UpdateNetworkFallback() {
    auto& wifi = WifiManager::GetInstance();
    int64_t now = esp_timer_get_time();
    if (wifi.IsConnected()) {
        wifi_down_since_us_ = 0;
        auto_ap_tried_ = false;
        return;
    }
    if (wifi.IsConfigMode()) {
        // The user can already see Xiaozhi-XXXX and configure it.
        wifi_down_since_us_ = 0;
        auto_ap_tried_ = true;
        return;
    }
    if (wifi_down_since_us_ == 0) {
        wifi_down_since_us_ = now;
        return;
    }
    // If a known network is gone for 90 seconds, expose the setup hotspot
    // again. This is the recovery path when the phone can no longer find the
    // old Xiaozhi SSID after a router reboot or password change.
    constexpr int64_t kFallbackUs = 90LL * 1000 * 1000;
    if (!auto_ap_tried_ && now - wifi_down_since_us_ >= kFallbackUs) {
        auto_ap_tried_ = true;
        ESP_LOGW(TAG, "Wi-Fi offline for 90s, reopening config AP");
        wifi.StartConfigAp();
        UpdateStatus();
    }
}

void SystemUi::PublishPresence() {
    BikeMqtt::GetInstance().Start(topic_, name_);
    BikeMqtt::GetInstance().PublishPresence();
    UpdateStatus();
}

void SystemUi::ActionCb(lv_event_t* event) {
    if (event == nullptr) {
        return;
    }
    auto action = static_cast<Action>(
        reinterpret_cast<intptr_t>(lv_event_get_user_data(event)));
    auto& self = GetInstance();
    switch (action) {
        case Action::OpenChat:
            self.ShowChatLocked();
            break;
        case Action::OpenBike:
            self.ShowBikeLocked();
            break;
        case Action::OpenSettings:
            self.ShowPageLocked(1);
            break;
        case Action::OpenLink:
            self.ShowPageLocked(2);
            break;
        case Action::BrightnessDown: {
            self.WakeLocked();
            int value = self.brightness_ - 10;
            if (value < 5) {
                value = 5;
            }
            self.ApplyBrightness(value, true);
            break;
        }
        case Action::BrightnessUp: {
            self.WakeLocked();
            int value = self.brightness_ + 10;
            if (value > 100) {
                value = 100;
            }
            self.ApplyBrightness(value, true);
            break;
        }
        case Action::CycleTimeout:
            self.CycleTimeout();
            break;
        case Action::SleepNow:
            self.EnterScreenOff();
            break;
        case Action::StartWifiAp:
            self.StartConfigAp();
            break;
        case Action::ReconnectWifi:
            self.ReconnectStation();
            break;
        case Action::PublishPresence:
            self.PublishPresence();
            break;
        case Action::ChatHome:
            self.ShowHomeLocked();
            break;
        case Action::ChatMic:
            Application::GetInstance().ToggleChatState();
            break;
        case Action::ChatBike:
            self.ShowBikeLocked();
            break;
        default:
            break;
    }
}

void SystemUi::PageGestureCb(lv_event_t* event) {
    lv_indev_t* indev = lv_indev_active();
    if (indev == nullptr) {
        return;
    }
    auto& self = GetInstance();
    self.WakeLocked();
    lv_dir_t dir = lv_indev_get_gesture_dir(indev);
    if (dir == LV_DIR_LEFT) {
        self.ShowPageLocked((self.current_page_ + 1) % 3);
    } else if (dir == LV_DIR_RIGHT) {
        self.ShowPageLocked((self.current_page_ + 2) % 3);
    }
}

void SystemUi::ChatGestureCb(lv_event_t* event) {
    lv_indev_t* indev = lv_indev_active();
    if (indev == nullptr) {
        return;
    }
    auto& self = GetInstance();
    self.WakeLocked();
    lv_dir_t dir = lv_indev_get_gesture_dir(indev);
    if (dir == LV_DIR_LEFT) {
        self.ShowBikeLocked();
    } else if (dir == LV_DIR_RIGHT) {
        self.ShowHomeLocked();
    }
}

void SystemUi::TouchEventCb(lv_event_t* event) {
    (void)event;
    GetInstance().WakeScreen();
}

void SystemUi::TickCb(lv_timer_t* timer) {
    auto* self = static_cast<SystemUi*>(lv_timer_get_user_data(timer));
    if (self == nullptr) {
        self = &GetInstance();
    }
    self->UpdateIdle();
    self->tick_phase_ = (self->tick_phase_ + 1) % 10;
    if (self->tick_phase_ == 0) {
        self->UpdateNetworkFallback();
    }
    if (!self->screen_off_) {
        if (self->tick_phase_ == 0) {
            self->UpdateStatus();
        }
    }
}
