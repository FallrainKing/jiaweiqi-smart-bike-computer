#ifndef _BIKE_UI_H_
#define _BIKE_UI_H_

#include <lvgl.h>

#include <atomic>
#include <functional>
#include <mutex>

class Display;
class AdcBatteryMonitor;

// 「贾维骑」bike computer UI mode.
//
// Runs on top of the xiaozhi UI without disturbing it: entering loads the
// bike screens (S0 splash -> S1 home -> S4 pet, with an S2 proactive-alert
// overlay, an S3 nav page and an S5 agent-notification overlay), exiting
// restores the xiaozhi screen. The voice assistant keeps running in both
// modes, so "你好小智" still works while the bike UI is on screen.
//
// Data sources: ride speed/odometer come from the companion phone app over
// MQTT (see bike_mqtt.h). Without fresh phone data the computer shows zero
// and an explicit waiting indicator; it never invents speed or distance.
class BikeUi {
public:
    static BikeUi& GetInstance();

    void Enter(Display* display, AdcBatteryMonitor* battery, const char* mqtt_topic);
    void Exit();
    bool IsActive() const { return active_.load(); }

    // BOOT key dispatch. Called from the button task; locks the display.
    void OnButtonShort();

    // Touch-screen shortcut back to the chat/system shell. Called from LVGL.
    void SetChatRequestCallback(std::function<void()> callback);
    // Touch-screen shortcut back to the system launcher. Called from LVGL.
    void SetHomeRequestCallback(std::function<void()> callback);

    // Seconds since bike mode was entered (for the SD ride logger).
    int RideSeconds() const { return ride_sec_.load(); }

    // Phone GPS ride data: speed in 0.1 km/h, session odometer in meters,
    // altitude in meters. Meter resolution avoids losing short rides to
    // 0.1 km rounding.
    void OnRideData(int32_t speed_x10, int32_t odo_m, float ele);

    // Navigation guidance pushed by the phone (OSRM route). action is one of
    // left/right/straight/uturn/roundabout/arrive; active=false clears S3.
    void OnNavData(bool active, const char* action, const char* instruction,
                   const char* road, int distance_m, int remain_m, const char* dest);

    // Pet interaction from the phone: feed / play / poke.
    void OnPetAction(const char* action);

    // --- Called from the MQTT task (bike_mqtt) ---
    // Live weather from the phone. Updates the compact weather readout and,
    // when alert is true, shows the S2 weather overlay.
    void UpdateWeather(const char* description, int temp_c, int wind_kmh,
                       int precipitation, bool severe, bool alert,
                       const char* line1, const char* line2);
    // Legacy wrapper retained for callers that only have alert text.
    void ShowWeatherAlert(const char* line1, const char* line2);
    // Agent/external notification (S5). Queued if bike mode is off.
    void ShowNotify(const char* title, const char* body);

private:
    BikeUi() = default;

    void BuildScreens();
    void DestroyScreens();
    void AddHomeChip(lv_obj_t* screen);
    void AddChatChip(lv_obj_t* screen);
    void LoadScreen(lv_obj_t* screen, lv_screen_load_anim_t anim = LV_SCR_LOAD_ANIM_NONE);
    void ShowAlert();
    void DismissAlert(bool go_nav);
    void DismissNotify();
    // Page navigation shared by the BOOT key and touch gestures.
    void SwitchPage(bool forward);
    // Pixel pet helpers (all called with the display lock held / LVGL ctx).
    void DrawPet(bool blink);
    void ShowBubble(const char* text);
    void PokePet(int mood_delta, const char* bubble_text);
    void StartPetBounce();
    void UpdateTick();
    void ApplySpeedLayout();
    void UpdateBattery();
    void PersistTotal();

    static void TimerCb(lv_timer_t* timer);
    static void AlertStayCb(lv_event_t* event);
    static void AlertNavCb(lv_event_t* event);
    static void NotifyOkCb(lv_event_t* event);
    static void GestureCb(lv_event_t* event);
    static void HomeChipCb(lv_event_t* event);
    static void ChatChipCb(lv_event_t* event);
    static void PetTapCb(lv_event_t* event);
    static void PetFeedCb(lv_event_t* event);
    static void PetPlayCb(lv_event_t* event);
    static void BubbleHideCb(lv_timer_t* timer);
    static void HeartAnimCb(void* var, int32_t value);
    static void HeartReadyCb(lv_anim_t* anim);

    std::atomic<bool> active_{false};
    Display* display_ = nullptr;
    AdcBatteryMonitor* battery_ = nullptr;

    lv_obj_t* xiaozhi_screen_ = nullptr;
    lv_obj_t* splash_screen_ = nullptr;
    lv_obj_t* home_screen_ = nullptr;
    lv_obj_t* pet_screen_ = nullptr;
    lv_obj_t* nav_screen_ = nullptr;
    lv_obj_t* alert_screen_ = nullptr;
    lv_obj_t* notify_screen_ = nullptr;
    lv_obj_t* stats_screen_ = nullptr;
    lv_obj_t* current_screen_ = nullptr;
    bool alert_shown_ = false;
    bool notify_shown_ = false;
    bool nav_active_ = false;

    // S1 widgets.
    lv_obj_t* speed_arc_ = nullptr;
    lv_obj_t* speed_label_ = nullptr;
    lv_obj_t* dist_tile_ = nullptr;
    lv_obj_t* dist_value_label_ = nullptr;
    lv_obj_t* time_tile_ = nullptr;
    lv_obj_t* time_value_label_ = nullptr;
    lv_obj_t* turn_chip_ = nullptr;
    lv_obj_t* turn_arrow_label_ = nullptr;
    lv_obj_t* turn_title_label_ = nullptr;
    lv_obj_t* turn_dist_label_ = nullptr;
    lv_obj_t* batt_home_label_ = nullptr;
    lv_obj_t* batt_splash_label_ = nullptr;
    lv_obj_t* conn_label_ = nullptr;  // phone-link / auto-pause indicator
    lv_obj_t* weather_label_ = nullptr;

    // S7 ride-stats widgets.
    lv_obj_t* avg_value_label_ = nullptr;
    lv_obj_t* max_value_label_ = nullptr;
    lv_obj_t* odo_value_label_ = nullptr;
    lv_obj_t* ele_value_label_ = nullptr;

    // S2 widgets with live text.
    lv_obj_t* alert_line1_label_ = nullptr;
    lv_obj_t* alert_line2_label_ = nullptr;

    // S5 widgets.
    lv_obj_t* notify_title_label_ = nullptr;
    lv_obj_t* notify_body_label_ = nullptr;

    // S3 navigation detail labels (updated from MQTT, no longer static).
    lv_obj_t* nav_title_label_ = nullptr;
    lv_obj_t* nav_arrow_label_ = nullptr;
    lv_obj_t* nav_dist_value_label_ = nullptr;
    lv_obj_t* nav_unit_label_ = nullptr;
    lv_obj_t* nav_dest_label_ = nullptr;

    // S4 pet widgets (pixel pet, Digimon-style stages & interactions).
    lv_obj_t* pet_card_ = nullptr;
    lv_obj_t* pet_holder_ = nullptr;
    lv_obj_t* pet_canvas_ = nullptr;
    lv_obj_t* bubble_box_ = nullptr;
    lv_obj_t* bubble_label_ = nullptr;
    lv_obj_t* pet_level_label_ = nullptr;
    lv_obj_t* pet_stage_label_ = nullptr;
    lv_obj_t* pet_dist_label_ = nullptr;
    lv_obj_t* pet_mood_bar_ = nullptr;
    lv_obj_t* pet_mood_label_ = nullptr;
    int pet_mood_ = 70;
    int pet_stage_ = 0;
    bool pet_blink_ = false;
    int32_t pet_base_y_ = 0;
    lv_timer_t* bubble_timer_ = nullptr;

    lv_timer_t* timer_ = nullptr;
    std::function<void()> chat_request_cb_;
    std::function<void()> home_request_cb_;

    // Riding data. Only fresh phone data is used; stale data becomes zero.
    std::atomic<int> ride_sec_{0};
    int32_t speed_x10_ = 0;      // km/h * 10
    int32_t odo_x10_ = 0;        // session distance, km * 10 (display only)
    int32_t total_m_ = 0;        // lifetime distance in meters, persisted in NVS
    bool phone_fresh_ = false;
    int last_phone_tick_ = -100;
    int32_t phone_odo_m_ = 0;    // last session odometer from the phone
    int32_t phone_odo_start_m_ = 0;  // phone odometer when bike mode was entered
    bool odo_baseline_pending_ = true;

    char weather_desc_[32] = {0};
    int weather_temp_c_ = 0;
    bool weather_valid_ = false;
    bool weather_severe_ = false;
    bool pending_weather_alert_ = false;
    char pending_weather_line1_[64] = {0};
    char pending_weather_line2_[64] = {0};

    // Ride statistics (standard bike-computer fields).
    int32_t max_speed_x10_ = 0;
    int moving_sec_ = 0;  // auto-pause: only counts while moving
    float altitude_ = 0.0f;
    bool have_altitude_ = false;

    char mqtt_topic_[64] = {0};
    std::mutex notify_mutex_;
    char pending_notify_title_[64] = {0};
    char pending_notify_body_[128] = {0};
    bool has_pending_notify_ = false;
};

#endif  // _BIKE_UI_H_
