#ifndef _BIKE_UI_H_
#define _BIKE_UI_H_

#include <lvgl.h>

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
// MQTT when fresh (see bike_mqtt.h); without phone data the UI falls back
// to a simulated speed so the device still demos standalone.
class BikeUi {
public:
    static BikeUi& GetInstance();

    void Enter(Display* display, AdcBatteryMonitor* battery, const char* mqtt_topic);
    void Exit();
    bool IsActive() const { return active_; }

    // BOOT key dispatch. Called from the button task; locks the display.
    void OnButtonShort();

    // Seconds since bike mode was entered (for the SD ride logger).
    int RideSeconds() const { return ride_sec_; }

    // Phone GPS ride data: speed in 0.1 km/h, odo in 0.1 km (session),
    // altitude in meters.
    void OnRideData(int32_t speed_x10, int32_t odo_x10, float ele);

    // --- Called from the MQTT task (bike_mqtt) ---
    // Proactive weather alert (S2) with live text from the phone.
    void ShowWeatherAlert(const char* line1, const char* line2);
    // Agent/external notification (S5). Queued if bike mode is off.
    void ShowNotify(const char* title, const char* body);

private:
    BikeUi() = default;

    void BuildScreens();
    void DestroyScreens();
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
    static void PetTapCb(lv_event_t* event);
    static void PetFeedCb(lv_event_t* event);
    static void PetPlayCb(lv_event_t* event);
    static void BubbleHideCb(lv_timer_t* timer);
    static void HeartAnimCb(void* var, int32_t value);
    static void HeartReadyCb(lv_anim_t* anim);

    bool active_ = false;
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

    // S1 widgets.
    lv_obj_t* speed_arc_ = nullptr;
    lv_obj_t* speed_label_ = nullptr;
    lv_obj_t* dist_tile_ = nullptr;
    lv_obj_t* dist_value_label_ = nullptr;
    lv_obj_t* time_tile_ = nullptr;
    lv_obj_t* time_value_label_ = nullptr;
    lv_obj_t* turn_chip_ = nullptr;
    lv_obj_t* batt_home_label_ = nullptr;
    lv_obj_t* batt_splash_label_ = nullptr;
    lv_obj_t* conn_label_ = nullptr;  // phone-link / auto-pause indicator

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

    // Riding data. Phone data (MQTT) wins while fresh; otherwise simulated.
    int ride_sec_ = 0;
    int32_t speed_x10_ = 0;      // km/h * 10
    int32_t odo_x10_ = 0;        // session distance, km * 10
    int32_t total_km_x10_ = 0;   // lifetime distance persisted in NVS
    int next_alert_sec_ = 0;
    bool phone_fresh_ = false;
    int last_phone_tick_ = -100;
    int32_t phone_odo_x10_ = 0;

    // Ride statistics (standard bike-computer fields).
    int32_t max_speed_x10_ = 0;
    int moving_sec_ = 0;  // auto-pause: only counts while moving
    float altitude_ = 0.0f;
    bool have_altitude_ = false;

    char mqtt_topic_[64] = {0};
    char pending_notify_title_[64] = {0};
    char pending_notify_body_[128] = {0};
    bool has_pending_notify_ = false;
};

#endif  // _BIKE_UI_H_
