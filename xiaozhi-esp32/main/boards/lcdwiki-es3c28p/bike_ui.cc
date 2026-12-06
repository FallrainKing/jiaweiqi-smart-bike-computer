#include "bike_ui.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <utility>
#include <esp_log.h>

#include "adc_battery_monitor.h"
#include "application.h"
#include "display/display.h"
#include "settings.h"
#include "pet_art.h"

#include <esp_random.h>
#include "misc/lv_anim.h"

// Full-coverage CJK text font for arbitrary user-pushed text (GB2312 common
// set + ASCII, generated from Noto Sans CJK SC via lv_font_conv; see
// noto_sc_20.c). FontAwesome symbol glyphs live in the montserrat fonts.
LV_FONT_DECLARE(noto_sc_20);
LV_FONT_DECLARE(lv_font_montserrat_14);
LV_FONT_DECLARE(lv_font_montserrat_32);
LV_FONT_DECLARE(lv_font_montserrat_48);

#define TAG "BikeUi"

namespace {

constexpr uint32_t kColBg = 0x0B0F14;         // screen background
constexpr uint32_t kColCard = 0x161C26;       // card surface
constexpr uint32_t kColArcTrack = 0x2A3140;   // gauge track
constexpr uint32_t kColAccent = 0x4C8DFF;     // accent blue
constexpr uint32_t kColAmber = 0xF5B94A;      // warning / turns only
constexpr uint32_t kColWhite = 0xF2F5FA;      // primary ink
constexpr uint32_t kColSecondary = 0x9AA7B8;  // secondary ink

constexpr int kSpeedRidingX10 = 150;  // >= 15.0 km/h switches to riding layout
constexpr int kMetersPerLevel = 10000;  // 10.0 km of lifetime distance per pet level

const lv_font_t* kTextFont = &noto_sc_20;  // 20px, full GB2312 coverage

lv_obj_t* CreateScreen() {
    lv_obj_t* screen = lv_obj_create(NULL);
    lv_obj_remove_style_all(screen);
    lv_obj_set_size(screen, 240, 320);
    lv_obj_set_style_bg_color(screen, lv_color_hex(kColBg), 0);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);
    // Screens must not scroll, otherwise drags never become gestures.
    lv_obj_clear_flag(screen, LV_OBJ_FLAG_SCROLLABLE);
    return screen;
}

lv_obj_t* CreateCard(lv_obj_t* parent, int x, int y, int w, int h) {
    lv_obj_t* card = lv_obj_create(parent);
    lv_obj_remove_style_all(card);
    lv_obj_set_pos(card, x, y);
    lv_obj_set_size(card, w, h);
    lv_obj_set_style_bg_color(card, lv_color_hex(kColCard), 0);
    lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(card, 12, 0);
    lv_obj_set_style_border_width(card, 0, 0);
    lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);
    return card;
}

lv_obj_t* AddLabel(lv_obj_t* parent, const char* text, const lv_font_t* font, uint32_t color,
                   lv_align_t align, int x_ofs, int y_ofs) {
    lv_obj_t* label = lv_label_create(parent);
    lv_label_set_text(label, text);
    lv_obj_set_style_text_font(label, font, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(color), 0);
    lv_obj_align(label, align, x_ofs, y_ofs);
    return label;
}

lv_obj_t* AddTopBar(lv_obj_t* screen, lv_obj_t** battery_out) {
    lv_obj_t* battery =
        AddLabel(screen, "--%", kTextFont, kColSecondary, LV_ALIGN_TOP_RIGHT, -64, 4);
    if (battery_out != nullptr) {
        *battery_out = battery;
    }
    return battery;
}

lv_obj_t* AddFooter(lv_obj_t* screen, const char* text) {
    return AddLabel(screen, text, kTextFont, kColSecondary, LV_ALIGN_BOTTOM_MID, 0, -4);
}

}  // namespace

BikeUi& BikeUi::GetInstance() {
    static BikeUi instance;
    return instance;
}

void BikeUi::SetChatRequestCallback(std::function<void()> callback) {
    chat_request_cb_ = std::move(callback);
}

void BikeUi::SetHomeRequestCallback(std::function<void()> callback) {
    home_request_cb_ = std::move(callback);
}

void BikeUi::AddHomeChip(lv_obj_t* screen) {
    lv_obj_t* button = lv_button_create(screen);
    lv_obj_remove_style_all(button);
    lv_obj_set_size(button, 54, 30);
    lv_obj_align(button, LV_ALIGN_TOP_LEFT, 4, 2);
    lv_obj_set_style_bg_color(button, lv_color_hex(kColCard), 0);
    lv_obj_set_style_bg_opa(button, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(button, 10, 0);
    lv_obj_set_style_border_width(button, 1, 0);
    lv_obj_set_style_border_color(button, lv_color_hex(kColSecondary), 0);
    lv_obj_add_event_cb(button, HomeChipCb, LV_EVENT_CLICKED, this);
    AddLabel(button, "菜单", kTextFont, kColWhite, LV_ALIGN_CENTER, 0, 0);
}

void BikeUi::AddChatChip(lv_obj_t* screen) {
    lv_obj_t* button = lv_button_create(screen);
    lv_obj_remove_style_all(button);
    lv_obj_set_size(button, 52, 30);
    lv_obj_align(button, LV_ALIGN_TOP_RIGHT, -4, 2);
    lv_obj_set_style_bg_color(button, lv_color_hex(kColCard), 0);
    lv_obj_set_style_bg_opa(button, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(button, 10, 0);
    lv_obj_set_style_border_width(button, 1, 0);
    lv_obj_set_style_border_color(button, lv_color_hex(kColAccent), 0);
    lv_obj_add_event_cb(button, ChatChipCb, LV_EVENT_CLICKED, this);
    AddLabel(button, "聊天", kTextFont, kColWhite, LV_ALIGN_CENTER, 0, 0);
}

void BikeUi::Enter(Display* display, AdcBatteryMonitor* battery, const char* mqtt_topic) {
    if (active_ || display == nullptr) {
        return;
    }
    display_ = display;
    battery_ = battery;
    if (mqtt_topic != nullptr) {
        snprintf(mqtt_topic_, sizeof(mqtt_topic_), "%s", mqtt_topic);
    }

    Settings settings("bike", true);
    // Migrate from the old 0.1 km counter if this is the first boot with the
    // meter-accurate odometer.
    int32_t stored_total_m = settings.GetInt("total_m", -1);
    total_m_ = stored_total_m >= 0
                   ? stored_total_m
                   : settings.GetInt("total_km_x10", 0) * 100;
    pet_mood_ = settings.GetInt("pet_mood", 70);
    pet_stage_ = 0;
    pet_blink_ = false;
    ride_sec_ = 0;
    odo_x10_ = 0;
    speed_x10_ = 0;
    current_screen_ = nullptr;
    alert_shown_ = false;
    notify_shown_ = false;
    nav_active_ = false;
    phone_fresh_ = false;
    phone_odo_m_ = 0;
    phone_odo_start_m_ = 0;
    odo_baseline_pending_ = true;
    last_phone_tick_ = -100;
    moving_sec_ = 0;
    max_speed_x10_ = 0;
    altitude_ = 0.0f;
    have_altitude_ = false;

    {
        DisplayLockGuard guard(display_);
        xiaozhi_screen_ = lv_screen_active();
        BuildScreens();
        if (weather_valid_ && weather_label_ != nullptr) {
            char weather[40];
            snprintf(weather, sizeof(weather), "%s %d°C", weather_desc_, weather_temp_c_);
            lv_label_set_text(weather_label_, weather);
            lv_obj_set_style_text_color(
                weather_label_,
                lv_color_hex(weather_severe_ ? kColAmber : kColSecondary), 0);
        }
        LoadScreen(splash_screen_);
        timer_ = lv_timer_create(TimerCb, 1000, this);
    }
    active_ = true;
    ESP_LOGI(TAG, "Bike UI mode entered, xiaozhi UI preserved underneath");

    char pending_title[64] = {0};
    char pending_body[128] = {0};
    bool has_pending = false;
    {
        std::lock_guard<std::mutex> lock(notify_mutex_);
        has_pending = has_pending_notify_;
        if (has_pending) {
            snprintf(pending_title, sizeof(pending_title), "%s", pending_notify_title_);
            snprintf(pending_body, sizeof(pending_body), "%s", pending_notify_body_);
            has_pending_notify_ = false;
        }
    }
    if (has_pending) {
        ShowNotify(pending_title, pending_body);
    }
    if (pending_weather_alert_) {
        pending_weather_alert_ = false;
        if (alert_line1_label_ != nullptr) {
            lv_label_set_text(alert_line1_label_, pending_weather_line1_);
        }
        if (alert_line2_label_ != nullptr) {
            lv_label_set_text(alert_line2_label_, pending_weather_line2_);
        }
        if (!notify_shown_) {
            ShowAlert();
        }
    }
}

void BikeUi::Exit() {
    if (!active_.exchange(false)) {
        return;
    }
    if (display_ != nullptr) {
        DisplayLockGuard guard(display_);
        PersistTotal();
        if (timer_ != nullptr) {
            lv_timer_del(timer_);
            timer_ = nullptr;
        }
        if (bubble_timer_ != nullptr) {
            lv_timer_del(bubble_timer_);
            bubble_timer_ = nullptr;
        }
        lv_screen_load(xiaozhi_screen_);
        DestroyScreens();
    }
    display_ = nullptr;
    battery_ = nullptr;
    ESP_LOGI(TAG, "Bike UI mode exited, xiaozhi UI restored");
}

void BikeUi::OnButtonShort() {
    if (!active_ || display_ == nullptr) {
        return;
    }
    DisplayLockGuard guard(display_);
    if (notify_shown_) {
        DismissNotify();
    } else if (alert_shown_) {
        DismissAlert(false);
    } else {
        SwitchPage(true);
    }
}

void BikeUi::SwitchPage(bool forward) {
    lv_obj_t* target = nullptr;
    lv_screen_load_anim_t anim = LV_SCR_LOAD_ANIM_MOVE_LEFT;
    if (forward) {
        if (current_screen_ == home_screen_) {
            target = stats_screen_;
            anim = LV_SCR_LOAD_ANIM_MOVE_LEFT;
        } else if (current_screen_ == stats_screen_) {
            target = pet_screen_;
            anim = LV_SCR_LOAD_ANIM_MOVE_LEFT;
        } else {
            target = home_screen_;
            anim = LV_SCR_LOAD_ANIM_MOVE_RIGHT;
        }
    } else {
        if (current_screen_ == stats_screen_) {
            target = home_screen_;
            anim = LV_SCR_LOAD_ANIM_MOVE_RIGHT;
        } else if (current_screen_ == pet_screen_) {
            target = stats_screen_;
            anim = LV_SCR_LOAD_ANIM_MOVE_RIGHT;
        } else {
            target = home_screen_;
            anim = LV_SCR_LOAD_ANIM_MOVE_RIGHT;
        }
    }
    if (target == nullptr) {
        return;
    }
    current_screen_ = target;
    LoadScreen(target, anim);
}

void BikeUi::GestureCb(lv_event_t* event) {
    lv_indev_t* indev = lv_indev_active();
    if (indev == nullptr) {
        return;
    }
    lv_dir_t dir = lv_indev_get_gesture_dir(indev);
    auto* self = static_cast<BikeUi*>(lv_event_get_user_data(event));
    if (dir == LV_DIR_LEFT) {
        // Overlays are dismissed/confirmed via their buttons only.
        if (!self->alert_shown_ && !self->notify_shown_) {
            self->SwitchPage(true);
        }
    } else if (dir == LV_DIR_RIGHT) {
        if (self->notify_shown_) {
            self->DismissNotify();
        } else if (self->alert_shown_) {
            self->DismissAlert(false);
        } else {
            self->SwitchPage(false);
        }
    }
}

void BikeUi::ChatChipCb(lv_event_t* event) {
    auto* self = static_cast<BikeUi*>(lv_event_get_user_data(event));
    if (self == nullptr || !self->chat_request_cb_) {
        return;
    }
    auto callback = self->chat_request_cb_;
    Application::GetInstance().Schedule([callback]() { callback(); });
}

void BikeUi::HomeChipCb(lv_event_t* event) {
    auto* self = static_cast<BikeUi*>(lv_event_get_user_data(event));
    if (self == nullptr || !self->home_request_cb_) {
        return;
    }
    auto callback = self->home_request_cb_;
    Application::GetInstance().Schedule([callback]() { callback(); });
}

void BikeUi::BuildScreens() {
    // ---- S0 splash -------------------------------------------------------
    splash_screen_ = CreateScreen();
    AddLabel(splash_screen_, "贾维骑", kTextFont, kColWhite, LV_ALIGN_CENTER, 0, -50);
    AddLabel(splash_screen_, "AI 智能码表", kTextFont, kColSecondary, LV_ALIGN_CENTER, 0, -10);
    batt_splash_label_ =
        AddLabel(splash_screen_, "电量 --%", kTextFont, kColSecondary, LV_ALIGN_CENTER, 0, 30);
    AddLabel(splash_screen_, mqtt_topic_, &lv_font_montserrat_14, kColSecondary, LV_ALIGN_CENTER,
             0, 62);
    AddFooter(splash_screen_, "顶部菜单回主页 · 聊天回小智");
    AddHomeChip(splash_screen_);
    AddChatChip(splash_screen_);

    // ---- S1 riding home (portrait: gauge on top, tiles in a bottom row) ----
    // Riding (>=15 km/h): the tile row hides and the amber turn chip takes
    // its place (low-interference rule).
    home_screen_ = CreateScreen();
    AddTopBar(home_screen_, &batt_home_label_);
    AddHomeChip(home_screen_);
    AddChatChip(home_screen_);

    lv_obj_t* gauge_card = CreateCard(home_screen_, 8, 32, 224, 160);
    speed_arc_ = lv_arc_create(gauge_card);
    lv_obj_remove_style_all(speed_arc_);
    lv_obj_set_size(speed_arc_, 140, 140);
    lv_obj_align(speed_arc_, LV_ALIGN_TOP_MID, 0, 10);
    lv_arc_set_rotation(speed_arc_, 135);
    lv_arc_set_bg_angles(speed_arc_, 0, 270);
    lv_arc_set_range(speed_arc_, 0, 40);
    lv_arc_set_value(speed_arc_, 0);
    lv_obj_remove_style(speed_arc_, NULL, LV_PART_KNOB);
    lv_obj_clear_flag(speed_arc_, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_arc_color(speed_arc_, lv_color_hex(kColArcTrack), LV_PART_MAIN);
    lv_obj_set_style_arc_width(speed_arc_, 12, LV_PART_MAIN);
    lv_obj_set_style_arc_color(speed_arc_, lv_color_hex(kColAccent), LV_PART_INDICATOR);
    lv_obj_set_style_arc_width(speed_arc_, 12, LV_PART_INDICATOR);
    lv_obj_set_style_arc_rounded(speed_arc_, true, LV_PART_MAIN);
    lv_obj_set_style_arc_rounded(speed_arc_, true, LV_PART_INDICATOR);
    speed_label_ = AddLabel(speed_arc_, "0.0", &lv_font_montserrat_32, kColWhite, LV_ALIGN_CENTER,
                            0, -10);
    AddLabel(speed_arc_, "km/h", &lv_font_montserrat_14, kColSecondary, LV_ALIGN_CENTER, 0, 22);
    weather_label_ = AddLabel(gauge_card, "--", kTextFont, kColSecondary,
                              LV_ALIGN_BOTTOM_RIGHT, -8, -2);

    dist_tile_ = CreateCard(home_screen_, 8, 200, 108, 72);
    AddLabel(dist_tile_, "里程", kTextFont, kColSecondary, LV_ALIGN_TOP_LEFT, 8, 4);
    dist_value_label_ = AddLabel(dist_tile_, "0.0", &lv_font_montserrat_32, kColWhite,
                                 LV_ALIGN_BOTTOM_LEFT, 8, -6);
    AddLabel(dist_tile_, "km", &lv_font_montserrat_14, kColSecondary, LV_ALIGN_BOTTOM_RIGHT, -8,
             -10);

    time_tile_ = CreateCard(home_screen_, 124, 200, 108, 72);
    AddLabel(time_tile_, "时间", kTextFont, kColSecondary, LV_ALIGN_TOP_LEFT, 8, 4);
    time_value_label_ = AddLabel(time_tile_, "00:00", &lv_font_montserrat_32, kColWhite,
                                 LV_ALIGN_BOTTOM_LEFT, 8, -6);

    turn_chip_ = CreateCard(home_screen_, 8, 200, 224, 72);
    lv_obj_set_style_border_color(turn_chip_, lv_color_hex(kColAmber), 0);
    lv_obj_set_style_border_width(turn_chip_, 2, 0);
    turn_arrow_label_ = AddLabel(turn_chip_, LV_SYMBOL_RIGHT, &lv_font_montserrat_48, kColAmber,
                                 LV_ALIGN_LEFT_MID, 14, 0);
    turn_title_label_ = AddLabel(turn_chip_, "下一转向 · 右转", kTextFont, kColSecondary,
                                 LV_ALIGN_LEFT_MID, 78, -16);
    turn_dist_label_ =
        AddLabel(turn_chip_, "300 米", kTextFont, kColWhite, LV_ALIGN_LEFT_MID, 78, 12);

    // Phone-link / auto-pause indicator, centered in the top bar.
    conn_label_ = AddLabel(home_screen_, "待数据", kTextFont, kColAmber, LV_ALIGN_TOP_MID,
                           0, 4);

    AddFooter(home_screen_, "滑动切页 · Hi ESP 语音");
    lv_obj_add_event_cb(home_screen_, GestureCb, LV_EVENT_GESTURE, this);

    // ---- S4 pixel pet (Digimon-style stages & interactions) ----------------
    pet_screen_ = CreateScreen();
    AddTopBar(pet_screen_, nullptr);
    AddHomeChip(pet_screen_);
    AddChatChip(pet_screen_);

    pet_card_ = CreateCard(pet_screen_, 8, 32, 224, 140);

    // Speech bubble (hidden until the pet talks).
    bubble_box_ = CreateCard(pet_card_, 60, 4, 156, 34);
    lv_obj_set_style_bg_color(bubble_box_, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_radius(bubble_box_, 12, 0);
    bubble_label_ = AddLabel(bubble_box_, "...", kTextFont, 0x1A2430, LV_ALIGN_CENTER, 0, 0);
    lv_obj_add_flag(bubble_box_, LV_OBJ_FLAG_HIDDEN);

    // Pet sprite on a canvas inside a holder (holder bounces, canvas jumps).
    pet_holder_ = lv_obj_create(pet_card_);
    lv_obj_remove_style_all(pet_holder_);
    lv_obj_set_size(pet_holder_, 48, 48);
    lv_obj_align(pet_holder_, LV_ALIGN_BOTTOM_MID, -46, -10);
    lv_obj_clear_flag(pet_holder_, LV_OBJ_FLAG_SCROLLABLE);

    pet_canvas_ = lv_canvas_create(pet_holder_);
    static uint8_t s_pet_buf[48 * 48 * 2];
    lv_canvas_set_buffer(pet_canvas_, s_pet_buf, 48, 48, LV_COLOR_FORMAT_RGB565);
    lv_obj_add_flag(pet_canvas_, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(pet_canvas_, PetTapCb, LV_EVENT_CLICKED, this);
    lv_obj_align(pet_canvas_, LV_ALIGN_CENTER, 0, 0);
    DrawPet(false);
    pet_base_y_ = lv_obj_get_y(pet_holder_);
    StartPetBounce();

    // Info card: level, stage, mood, distance.
    lv_obj_t* info_card = CreateCard(pet_screen_, 8, 180, 224, 88);
    pet_level_label_ = AddLabel(info_card, "Lv.1", &lv_font_montserrat_32, kColAccent,
                                LV_ALIGN_TOP_LEFT, 10, 4);
    pet_stage_label_ = AddLabel(info_card, petart::kStages[0].name, kTextFont, kColSecondary,
                                LV_ALIGN_TOP_LEFT, 86, 14);
    AddLabel(info_card, "心情", kTextFont, kColSecondary, LV_ALIGN_TOP_LEFT, 10, 42);
    pet_mood_bar_ = lv_bar_create(info_card);
    lv_obj_set_size(pet_mood_bar_, 104, 10);
    lv_obj_align(pet_mood_bar_, LV_ALIGN_TOP_LEFT, 58, 46);
    lv_bar_set_range(pet_mood_bar_, 0, 100);
    lv_bar_set_value(pet_mood_bar_, pet_mood_, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(pet_mood_bar_, lv_color_hex(kColArcTrack), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(pet_mood_bar_, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_bg_color(pet_mood_bar_, lv_color_hex(0x34C77B), LV_PART_INDICATOR);
    lv_obj_set_style_radius(pet_mood_bar_, 5, LV_PART_MAIN);
    lv_obj_set_style_radius(pet_mood_bar_, 5, LV_PART_INDICATOR);
    pet_mood_label_ = AddLabel(info_card, "70%", &lv_font_montserrat_14, kColWhite,
                               LV_ALIGN_TOP_RIGHT, -10, 42);
    pet_dist_label_ = AddLabel(info_card, "今日 +0.0 · 累计 0.0 km", kTextFont, kColWhite,
                               LV_ALIGN_BOTTOM_LEFT, 10, -6);

    // Interaction buttons.
    lv_obj_t* feed_btn = lv_button_create(pet_screen_);
    lv_obj_set_size(feed_btn, 108, 36);
    lv_obj_align(feed_btn, LV_ALIGN_BOTTOM_LEFT, 8, -8);
    lv_obj_set_style_bg_color(feed_btn, lv_color_hex(kColAccent), 0);
    lv_obj_set_style_radius(feed_btn, 18, 0);
    lv_obj_add_event_cb(feed_btn, PetFeedCb, LV_EVENT_CLICKED, this);
    AddLabel(feed_btn, "喂食", kTextFont, kColWhite, LV_ALIGN_CENTER, 0, 0);

    lv_obj_t* play_btn = lv_button_create(pet_screen_);
    lv_obj_set_size(play_btn, 108, 36);
    lv_obj_align(play_btn, LV_ALIGN_BOTTOM_RIGHT, -8, -8);
    lv_obj_set_style_bg_color(play_btn, lv_color_hex(0x34C77B), 0);
    lv_obj_set_style_radius(play_btn, 18, 0);
    lv_obj_add_event_cb(play_btn, PetPlayCb, LV_EVENT_CLICKED, this);
    AddLabel(play_btn, "玩耍", kTextFont, kColWhite, LV_ALIGN_CENTER, 0, 0);
    lv_obj_add_event_cb(pet_screen_, GestureCb, LV_EVENT_GESTURE, this);

    // ---- S7 ride stats (standard bike-computer fields) ----------------------

    // ---- S7 ride stats (standard bike-computer fields) ----------------------
    stats_screen_ = CreateScreen();
    AddTopBar(stats_screen_, nullptr);
    AddHomeChip(stats_screen_);
    AddChatChip(stats_screen_);

    lv_obj_t* avg_card = CreateCard(stats_screen_, 8, 32, 108, 128);
    AddLabel(avg_card, "均速", kTextFont, kColSecondary, LV_ALIGN_TOP_LEFT, 8, 6);
    avg_value_label_ = AddLabel(avg_card, "0.0", &lv_font_montserrat_32, kColAccent,
                                LV_ALIGN_BOTTOM_LEFT, 8, -6);
    AddLabel(avg_card, "km/h", &lv_font_montserrat_14, kColSecondary, LV_ALIGN_BOTTOM_RIGHT, -6,
             -10);

    lv_obj_t* max_card = CreateCard(stats_screen_, 124, 32, 108, 128);
    AddLabel(max_card, "最高", kTextFont, kColSecondary, LV_ALIGN_TOP_LEFT, 8, 6);
    max_value_label_ = AddLabel(max_card, "0.0", &lv_font_montserrat_32, kColAmber,
                                LV_ALIGN_BOTTOM_LEFT, 8, -6);
    AddLabel(max_card, "km/h", &lv_font_montserrat_14, kColSecondary, LV_ALIGN_BOTTOM_RIGHT, -6,
             -10);

    lv_obj_t* odo_card = CreateCard(stats_screen_, 8, 168, 108, 128);
    AddLabel(odo_card, "总里程", kTextFont, kColSecondary, LV_ALIGN_TOP_LEFT, 8, 6);
    odo_value_label_ = AddLabel(odo_card, "0.0", &lv_font_montserrat_32, kColWhite,
                                LV_ALIGN_BOTTOM_LEFT, 8, -6);
    AddLabel(odo_card, "km", &lv_font_montserrat_14, kColSecondary, LV_ALIGN_BOTTOM_RIGHT, -6,
             -10);

    lv_obj_t* ele_card = CreateCard(stats_screen_, 124, 168, 108, 128);
    AddLabel(ele_card, "海拔", kTextFont, kColSecondary, LV_ALIGN_TOP_LEFT, 8, 6);
    ele_value_label_ = AddLabel(ele_card, "--", &lv_font_montserrat_32, kColWhite,
                                LV_ALIGN_BOTTOM_LEFT, 8, -6);
    AddLabel(ele_card, "m", &lv_font_montserrat_14, kColSecondary, LV_ALIGN_BOTTOM_RIGHT, -6,
             -10);

    AddFooter(stats_screen_, "左右滑动切页 · 顶部菜单");
    lv_obj_add_event_cb(stats_screen_, GestureCb, LV_EVENT_GESTURE, this);

    // ---- S3 nav detail (static demo destination) ---------------------------
    nav_screen_ = CreateScreen();
    AddTopBar(nav_screen_, nullptr);
    AddHomeChip(nav_screen_);
    AddChatChip(nav_screen_);

    lv_obj_t* nav_card = CreateCard(nav_screen_, 8, 32, 224, 150);
    lv_obj_t* arrow_ring = lv_obj_create(nav_card);
    lv_obj_remove_style_all(arrow_ring);
    lv_obj_set_size(arrow_ring, 110, 110);
    lv_obj_align(arrow_ring, LV_ALIGN_CENTER, 0, 0);
    lv_obj_set_style_radius(arrow_ring, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_border_color(arrow_ring, lv_color_hex(kColAccent), 0);
    lv_obj_set_style_border_width(arrow_ring, 3, 0);
    nav_arrow_label_ = AddLabel(arrow_ring, LV_SYMBOL_RIGHT, &lv_font_montserrat_48, kColAmber,
                                LV_ALIGN_CENTER, 0, 0);

    lv_obj_t* nav_side = CreateCard(nav_screen_, 8, 190, 224, 80);
    nav_title_label_ = AddLabel(nav_side, "导航详情", kTextFont, kColAmber, LV_ALIGN_TOP_LEFT,
                                10, 8);
    nav_dist_value_label_ =
        AddLabel(nav_side, "--", &lv_font_montserrat_32, kColWhite, LV_ALIGN_TOP_LEFT, 10, 34);
    nav_unit_label_ = AddLabel(nav_side, "米", kTextFont, kColSecondary, LV_ALIGN_TOP_LEFT, 72,
                               46);
    nav_dest_label_ =
        AddLabel(nav_side, "等待 App 路线", kTextFont, kColWhite, LV_ALIGN_BOTTOM_LEFT, 10, -8);
    AddFooter(nav_screen_, "左右滑动切页");
    lv_obj_add_event_cb(nav_screen_, GestureCb, LV_EVENT_GESTURE, this);

    // ---- S2 proactive alert overlay (demo weather event) -------------------
    alert_screen_ = CreateScreen();
    lv_obj_set_style_bg_color(alert_screen_, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(alert_screen_, LV_OPA_70, 0);

    lv_obj_t* panel = CreateCard(alert_screen_, 10, 75, 220, 170);
    lv_obj_set_style_bg_color(panel, lv_color_hex(0x1C2333), 0);
    lv_obj_set_style_border_color(panel, lv_color_hex(kColAmber), 0);
    lv_obj_set_style_border_width(panel, 2, 0);
    AddLabel(panel, LV_SYMBOL_WARNING, &lv_font_montserrat_32, kColAmber, LV_ALIGN_TOP_LEFT, 10,
             8);
    AddLabel(panel, "天气提醒", kTextFont, kColAmber, LV_ALIGN_TOP_LEFT, 48, 14);
    alert_line1_label_ = AddLabel(panel, "前方可能有雷雨", kTextFont, kColWhite, LV_ALIGN_TOP_LEFT,
                                  12, 52);
    alert_line2_label_ = AddLabel(panel, "右转 300 米有咖啡店", kTextFont, kColWhite,
                                  LV_ALIGN_TOP_LEFT, 12, 80);

    lv_obj_t* stay_button = lv_button_create(panel);
    lv_obj_set_size(stay_button, 94, 42);
    lv_obj_align(stay_button, LV_ALIGN_BOTTOM_LEFT, 10, -10);
    lv_obj_set_style_bg_color(stay_button, lv_color_hex(kColArcTrack), 0);
    lv_obj_set_style_radius(stay_button, 21, 0);
    lv_obj_add_event_cb(stay_button, AlertStayCb, LV_EVENT_CLICKED, this);
    AddLabel(stay_button, "继续骑", kTextFont, kColWhite, LV_ALIGN_CENTER, 0, 0);

    lv_obj_t* nav_button = lv_button_create(panel);
    lv_obj_set_size(nav_button, 94, 42);
    lv_obj_align(nav_button, LV_ALIGN_BOTTOM_RIGHT, -10, -10);
    lv_obj_set_style_bg_color(nav_button, lv_color_hex(kColAccent), 0);
    lv_obj_set_style_radius(nav_button, 21, 0);
    lv_obj_add_event_cb(nav_button, AlertNavCb, LV_EVENT_CLICKED, this);
    AddLabel(nav_button, "去避雨", kTextFont, kColWhite, LV_ALIGN_CENTER, 0, 0);

    // Slide the panel in from above the screen.
    lv_obj_align(panel, LV_ALIGN_TOP_MID, 0, -190);
    lv_anim_t slide;
    lv_anim_init(&slide);
    lv_anim_set_var(&slide, panel);
    lv_anim_set_exec_cb(&slide, (lv_anim_exec_xcb_t)lv_obj_set_y);
    lv_anim_set_values(&slide, -190, 75);
    lv_anim_set_duration(&slide, 350);
    lv_anim_set_path_cb(&slide, lv_anim_path_ease_out);
    lv_anim_start(&slide);

    // ---- S5 agent notification overlay -------------------------------------
    notify_screen_ = CreateScreen();
    lv_obj_set_style_bg_color(notify_screen_, lv_color_hex(0x000000), 0);
    lv_obj_set_style_bg_opa(notify_screen_, LV_OPA_70, 0);

    lv_obj_t* notify_panel = CreateCard(notify_screen_, 10, 65, 220, 190);
    lv_obj_set_style_bg_color(notify_panel, lv_color_hex(0x1C2333), 0);
    lv_obj_set_style_border_color(notify_panel, lv_color_hex(kColAccent), 0);
    lv_obj_set_style_border_width(notify_panel, 2, 0);
    AddLabel(notify_panel, LV_SYMBOL_ENVELOPE, &lv_font_montserrat_32, kColAccent,
             LV_ALIGN_TOP_LEFT, 10, 8);
    notify_title_label_ = AddLabel(notify_panel, "通知", kTextFont, kColAccent,
                                   LV_ALIGN_TOP_LEFT, 48, 14);
    notify_body_label_ =
        AddLabel(notify_panel, "", kTextFont, kColWhite, LV_ALIGN_TOP_LEFT, 12, 52);
    lv_label_set_long_mode(notify_body_label_, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(notify_body_label_, 196);

    lv_obj_t* ok_button = lv_button_create(notify_panel);
    lv_obj_set_size(ok_button, 196, 42);
    lv_obj_align(ok_button, LV_ALIGN_BOTTOM_MID, 0, -10);
    lv_obj_set_style_bg_color(ok_button, lv_color_hex(kColAccent), 0);
    lv_obj_set_style_radius(ok_button, 21, 0);
    lv_obj_add_event_cb(ok_button, NotifyOkCb, LV_EVENT_CLICKED, this);
    AddLabel(ok_button, "知道了", kTextFont, kColWhite, LV_ALIGN_CENTER, 0, 0);
}

void BikeUi::DestroyScreens() {
    lv_obj_t* screens[] = {splash_screen_, home_screen_,  pet_screen_, nav_screen_,
                           alert_screen_,  notify_screen_, stats_screen_};
    for (lv_obj_t* screen : screens) {
        if (screen != nullptr) {
            lv_obj_delete(screen);
        }
    }
    splash_screen_ = nullptr;
    home_screen_ = nullptr;
    pet_screen_ = nullptr;
    nav_screen_ = nullptr;
    alert_screen_ = nullptr;
    nav_title_label_ = nullptr;
    nav_arrow_label_ = nullptr;
    nav_dist_value_label_ = nullptr;
    nav_unit_label_ = nullptr;
    nav_dest_label_ = nullptr;
    notify_screen_ = nullptr;
    stats_screen_ = nullptr;
    current_screen_ = nullptr;
    alert_line1_label_ = nullptr;
    alert_line2_label_ = nullptr;
    notify_title_label_ = nullptr;
    notify_body_label_ = nullptr;
    conn_label_ = nullptr;
    avg_value_label_ = nullptr;
    max_value_label_ = nullptr;
    odo_value_label_ = nullptr;
    ele_value_label_ = nullptr;
    pet_card_ = nullptr;
    pet_holder_ = nullptr;
    pet_canvas_ = nullptr;
    bubble_box_ = nullptr;
    bubble_label_ = nullptr;
    pet_level_label_ = nullptr;
    pet_stage_label_ = nullptr;
    pet_dist_label_ = nullptr;
    pet_mood_bar_ = nullptr;
    pet_mood_label_ = nullptr;
    speed_arc_ = nullptr;
    speed_label_ = nullptr;
    dist_tile_ = nullptr;
    dist_value_label_ = nullptr;
    time_tile_ = nullptr;
    time_value_label_ = nullptr;
    turn_chip_ = nullptr;
    turn_arrow_label_ = nullptr;
    turn_title_label_ = nullptr;
    turn_dist_label_ = nullptr;
    batt_home_label_ = nullptr;
    batt_splash_label_ = nullptr;
    pet_level_label_ = nullptr;
    pet_stage_label_ = nullptr;
    pet_dist_label_ = nullptr;
    pet_mood_bar_ = nullptr;
    pet_mood_label_ = nullptr;
}

void BikeUi::LoadScreen(lv_obj_t* screen, lv_screen_load_anim_t anim) {
    if (anim == LV_SCR_LOAD_ANIM_NONE) {
        lv_screen_load(screen);
    } else {
        lv_screen_load_anim(screen, anim, 250, 0, false);
    }
}

void BikeUi::ShowAlert() {
    if (notify_shown_) {
        return;  // never override an agent notification with the demo alert
    }
    alert_shown_ = true;
    LoadScreen(alert_screen_, LV_SCR_LOAD_ANIM_FADE_IN);
    ESP_LOGI(TAG, "Proactive alert shown");
}

void BikeUi::DismissAlert(bool go_nav) {
    alert_shown_ = false;
    if (go_nav) {
        current_screen_ = nav_screen_;
        LoadScreen(nav_screen_, LV_SCR_LOAD_ANIM_MOVE_LEFT);
    } else {
        LoadScreen(current_screen_ != nullptr ? current_screen_ : home_screen_,
                   LV_SCR_LOAD_ANIM_FADE_OUT);
    }
}

void BikeUi::ApplySpeedLayout() {
    bool riding = speed_x10_ >= kSpeedRidingX10;
    lv_obj_t* parked_only[] = {dist_tile_, time_tile_};
    for (lv_obj_t* obj : parked_only) {
        if (obj == nullptr) {
            continue;
        }
        if (riding) {
            lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_clear_flag(obj, LV_OBJ_FLAG_HIDDEN);
        }
    }
    if (turn_chip_ != nullptr) {
        if (riding) {
            lv_obj_clear_flag(turn_chip_, LV_OBJ_FLAG_HIDDEN);
        } else {
            lv_obj_add_flag(turn_chip_, LV_OBJ_FLAG_HIDDEN);
        }
    }
}

void BikeUi::UpdateBattery() {
    if (battery_ == nullptr) {
        return;
    }
    int level = battery_->GetBatteryLevel();
    char text[24];
    snprintf(text, sizeof(text), "%d%%", level);
    if (batt_home_label_ != nullptr) {
        lv_label_set_text(batt_home_label_, text);
    }
    if (batt_splash_label_ != nullptr) {
        char splash_text[48];
        snprintf(splash_text, sizeof(splash_text), "电量 %d%% · 等待手机数据", level);
        lv_label_set_text(batt_splash_label_, splash_text);
    }
}

void BikeUi::DismissNotify() {
    notify_shown_ = false;
    LoadScreen(current_screen_ != nullptr ? current_screen_ : home_screen_,
               LV_SCR_LOAD_ANIM_FADE_OUT);
}

void BikeUi::OnRideData(int32_t speed_x10, int32_t odo_m, float ele) {
    if (!active_ || display_ == nullptr) {
        return;
    }
    DisplayLockGuard guard(display_);
    if (!active_) {
        return;
    }
    if (speed_x10 < 0) {
        speed_x10 = 0;
    } else if (speed_x10 > 9990) {
        speed_x10 = 9990;
    }
    if (odo_m < 0) {
        odo_m = 0;
    }
    // The first frame after entering bike mode establishes the baseline; it
    // must not be added wholesale to lifetime distance (the phone may already
    // have been recording while the chat UI was open).
    if (odo_baseline_pending_) {
        phone_odo_m_ = odo_m;
        phone_odo_start_m_ = odo_m;
        odo_baseline_pending_ = false;
    } else if (odo_m + 50 < phone_odo_m_) {
        // A new phone ride starts again at 0; re-baseline without subtracting.
        phone_odo_m_ = odo_m;
        phone_odo_start_m_ = 0;
        moving_sec_ = 0;
        max_speed_x10_ = 0;
    } else {
        int32_t delta = odo_m - phone_odo_m_;
        if (delta > 0) {
            total_m_ += delta;
        }
        phone_odo_m_ = odo_m;
    }
    int32_t session_m = odo_m - phone_odo_start_m_;
    if (session_m < 0) {
        session_m = 0;
        phone_odo_start_m_ = odo_m;
    }
    odo_x10_ = (session_m + 50) / 100;
    speed_x10_ = speed_x10;
    if (std::isnan(ele)) {
        have_altitude_ = false;
    } else {
        altitude_ = ele;
        have_altitude_ = true;
    }
    phone_fresh_ = true;
    last_phone_tick_ = ride_sec_;
}

void BikeUi::OnNavData(bool active, const char* action, const char* instruction,
                       const char* road, int distance_m, int remain_m, const char* dest) {
    (void)remain_m;
    if (!active_ || display_ == nullptr) {
        return;
    }
    DisplayLockGuard guard(display_);
    if (!active_) {
        return;
    }
    if (!active) {
        nav_active_ = false;
        if (nav_title_label_ != nullptr) {
            lv_label_set_text(nav_title_label_, "导航结束");
        }
        if (nav_arrow_label_ != nullptr) {
            lv_label_set_text(nav_arrow_label_, LV_SYMBOL_OK);
        }
        if (nav_dist_value_label_ != nullptr) {
            lv_label_set_text(nav_dist_value_label_, "--");
        }
        if (nav_unit_label_ != nullptr) {
            lv_label_set_text(nav_unit_label_, "");
        }
        if (nav_dest_label_ != nullptr) {
            lv_label_set_text(nav_dest_label_, "已停止导航");
        }
        if (current_screen_ == nav_screen_) {
            current_screen_ = home_screen_;
            LoadScreen(home_screen_, LV_SCR_LOAD_ANIM_MOVE_RIGHT);
        }
        return;
    }

    const char* symbol = LV_SYMBOL_UP;
    if (action != nullptr) {
        if (strcmp(action, "left") == 0) {
            symbol = LV_SYMBOL_LEFT;
        } else if (strcmp(action, "right") == 0) {
            symbol = LV_SYMBOL_RIGHT;
        } else if (strcmp(action, "uturn") == 0 || strcmp(action, "roundabout") == 0) {
            symbol = LV_SYMBOL_REFRESH;
        } else if (strcmp(action, "arrive") == 0) {
            symbol = LV_SYMBOL_OK;
        }
    }
    if (nav_arrow_label_ != nullptr) {
        lv_label_set_text(nav_arrow_label_, symbol);
    }
    if (nav_title_label_ != nullptr) {
        char title[48];
        snprintf(title, sizeof(title), "导航 · %s",
                 (instruction != nullptr && instruction[0] != '\0') ? instruction : "直行");
        lv_label_set_text(nav_title_label_, title);
    }
    if (nav_dist_value_label_ != nullptr && nav_unit_label_ != nullptr) {
        char value[16];
        if (distance_m >= 1000) {
            snprintf(value, sizeof(value), "%.1f", distance_m / 1000.0f);
            lv_label_set_text(nav_unit_label_, "km");
        } else {
            snprintf(value, sizeof(value), "%d", distance_m > 0 ? distance_m : 0);
            lv_label_set_text(nav_unit_label_, "米");
        }
        lv_label_set_text(nav_dist_value_label_, value);
    }
    if (nav_dest_label_ != nullptr) {
        const char* label = (dest != nullptr && dest[0] != '\0') ? dest :
                            ((road != nullptr && road[0] != '\0') ? road : "目的地");
        lv_label_set_text(nav_dest_label_, label);
    }

    char turn_title[48];
    snprintf(turn_title, sizeof(turn_title), "下一转向 · %s",
             (instruction != nullptr && instruction[0] != '\0') ? instruction : "直行");
    if (turn_arrow_label_ != nullptr) {
        lv_label_set_text(turn_arrow_label_, symbol);
    }
    if (turn_title_label_ != nullptr) {
        lv_label_set_text(turn_title_label_, turn_title);
    }
    if (turn_dist_label_ != nullptr) {
        char turn_dist[16];
        if (distance_m >= 1000) {
            snprintf(turn_dist, sizeof(turn_dist), "%.1f km", distance_m / 1000.0f);
        } else {
            snprintf(turn_dist, sizeof(turn_dist), "%d 米", distance_m > 0 ? distance_m : 0);
        }
        lv_label_set_text(turn_dist_label_, turn_dist);
    }

    // Entering a new navigation session shows S3 once. Periodic guidance
    // updates must not yank the user away from the pet/stats pages.
    if (!nav_active_) {
        nav_active_ = true;
        if (!alert_shown_ && !notify_shown_ && current_screen_ == home_screen_) {
            current_screen_ = nav_screen_;
            LoadScreen(nav_screen_, LV_SCR_LOAD_ANIM_MOVE_LEFT);
        }
    }
}

void BikeUi::OnPetAction(const char* action) {
    if (action == nullptr) {
        return;
    }
    const bool feed = strcmp(action, "feed") == 0;
    const bool play = strcmp(action, "play") == 0;

    if (!active_ || display_ == nullptr) {
        return;
    }

    DisplayLockGuard guard(display_);
    if (!active_) {
        return;
    }
    if (feed) {
        PokePet(10, "好吃！谢谢你！");
    } else if (play) {
        PokePet(5, "耶！一起玩!");
    } else {
        PokePet(3, "陪我骑车!");
    }
}

void BikeUi::UpdateWeather(const char* description, int temp_c, int wind_kmh,
                           int precipitation, bool severe, bool alert,
                           const char* line1, const char* line2) {
    const char* desc = (description != nullptr && description[0] != '\0')
                           ? description
                           : "天气";
    snprintf(weather_desc_, sizeof(weather_desc_), "%s", desc);
    weather_temp_c_ = temp_c;
    weather_valid_ = true;
    weather_severe_ = severe;

    char generated1[64];
    char generated2[64];
    snprintf(generated1, sizeof(generated1), "%s · %d°C", desc, temp_c);
    snprintf(generated2, sizeof(generated2), "风速%dkm/h · 降雨%d%%", wind_kmh,
             precipitation);
    const char* text1 = (line1 != nullptr && line1[0] != '\0') ? line1 : generated1;
    const char* text2 = (line2 != nullptr && line2[0] != '\0') ? line2 : generated2;

    if (!active_ || display_ == nullptr) {
        if (alert) {
            snprintf(pending_weather_line1_, sizeof(pending_weather_line1_), "%s", text1);
            snprintf(pending_weather_line2_, sizeof(pending_weather_line2_), "%s", text2);
            pending_weather_alert_ = true;
        }
        return;
    }

    DisplayLockGuard guard(display_);
    if (!active_) {
        return;
    }
    if (weather_label_ != nullptr) {
        char compact[40];
        snprintf(compact, sizeof(compact), "%s %d°C", desc, temp_c);
        lv_label_set_text(weather_label_, compact);
        lv_obj_set_style_text_color(weather_label_,
                                    lv_color_hex(severe ? kColAmber : kColSecondary), 0);
    }
    if (!alert || notify_shown_) {
        return;
    }
    if (alert_line1_label_ != nullptr) {
        lv_label_set_text(alert_line1_label_, text1);
    }
    if (alert_line2_label_ != nullptr) {
        lv_label_set_text(alert_line2_label_, text2);
    }
    ShowAlert();
}

void BikeUi::ShowWeatherAlert(const char* line1, const char* line2) {
    UpdateWeather(nullptr, 0, 0, 0, true, true, line1, line2);
}

void BikeUi::ShowNotify(const char* title, const char* body) {
    if (!active_ || display_ == nullptr) {
        // Queue the latest notification for the next bike-mode session.
        std::lock_guard<std::mutex> lock(notify_mutex_);
        snprintf(pending_notify_title_, sizeof(pending_notify_title_), "%s",
                 title != nullptr ? title : "通知");
        snprintf(pending_notify_body_, sizeof(pending_notify_body_), "%s",
                 body != nullptr ? body : "");
        has_pending_notify_ = true;
        return;
    }
    DisplayLockGuard guard(display_);
    if (!active_) {
        std::lock_guard<std::mutex> lock(notify_mutex_);
        snprintf(pending_notify_title_, sizeof(pending_notify_title_), "%s",
                 title != nullptr ? title : "通知");
        snprintf(pending_notify_body_, sizeof(pending_notify_body_), "%s",
                 body != nullptr ? body : "");
        has_pending_notify_ = true;
        return;
    }
    if (alert_shown_) {
        DismissAlert(false);
    }
    if (notify_title_label_ != nullptr) {
        lv_label_set_text(notify_title_label_, title != nullptr ? title : "通知");
    }
    if (notify_body_label_ != nullptr) {
        lv_label_set_text(notify_body_label_, body != nullptr ? body : "");
    }
    notify_shown_ = true;
    LoadScreen(notify_screen_, LV_SCR_LOAD_ANIM_FADE_IN);
    ESP_LOGI(TAG, "Agent notification: %s", title != nullptr ? title : "通知");
}

void BikeUi::NotifyOkCb(lv_event_t* event) {
    static_cast<BikeUi*>(lv_event_get_user_data(event))->DismissNotify();
}

void BikeUi::UpdateTick() {
    ride_sec_++;

    // Only fresh phone GPS data is displayed. Never invent speed/distance on
    // a real bike computer: stale data becomes zero after 8 seconds.
    bool use_phone = phone_fresh_ && (ride_sec_ - last_phone_tick_) < 8;
    bool moving = false;
    if (!use_phone) {
        speed_x10_ = 0;
        phone_fresh_ = false;
    } else {
        // Auto-pause: below 3 km/h the clock and stats hold still.
        moving = speed_x10_ >= 30;
    }
    if (moving) {
        moving_sec_++;
        if (speed_x10_ > max_speed_x10_) {
            max_speed_x10_ = speed_x10_;
        }
    }

    if (speed_arc_ != nullptr) {
        int32_t arc_value = speed_x10_ / 10;
        if (arc_value > 40) {
            arc_value = 40;
        }
        lv_arc_set_value(speed_arc_, (int)arc_value);
    }
    if (speed_label_ != nullptr) {
        char text[16];
        snprintf(text, sizeof(text), "%ld.%ld", (long)(speed_x10_ / 10), (long)(speed_x10_ % 10));
        lv_label_set_text(speed_label_, text);
    }
    if (dist_value_label_ != nullptr) {
        char text[24];
        snprintf(text, sizeof(text), "%ld.%ld", (long)(odo_x10_ / 10), (long)(odo_x10_ % 10));
        lv_label_set_text(dist_value_label_, text);
    }
    if (time_value_label_ != nullptr) {
        char text[24];
        snprintf(text, sizeof(text), "%02d:%02d", moving_sec_ / 3600,
                 (moving_sec_ / 60) % 60);
        lv_label_set_text(time_value_label_, text);
    }
    if (ride_sec_ % 10 == 1) {
        UpdateBattery();
    }
    // Ride stats page + connection/pause indicator.
    // Average speed in 0.1 km/h from session metres:
    // (m / 1000) / (sec / 3600) * 10 = m * 36 / sec.
    int32_t session_m = phone_odo_m_ - phone_odo_start_m_;
    if (session_m < 0) {
        session_m = 0;
    }
    int32_t avg_x10 = moving_sec_ > 10
                          ? (int32_t)(((int64_t)session_m * 36) / moving_sec_)
                          : 0;
    if (avg_value_label_ != nullptr) {
        char text[16];
        snprintf(text, sizeof(text), "%ld.%ld", (long)(avg_x10 / 10), (long)(avg_x10 % 10));
        lv_label_set_text(avg_value_label_, text);
    }
    if (max_value_label_ != nullptr) {
        char text[16];
        snprintf(text, sizeof(text), "%ld.%ld", (long)(max_speed_x10_ / 10),
                 (long)(max_speed_x10_ % 10));
        lv_label_set_text(max_value_label_, text);
    }
    if (odo_value_label_ != nullptr) {
        char text[16];
        int32_t total_x10 = total_m_ / 100;
        snprintf(text, sizeof(text), "%ld.%ld", (long)(total_x10 / 10),
                 (long)(total_x10 % 10));
        lv_label_set_text(odo_value_label_, text);
    }
    if (ele_value_label_ != nullptr) {
        char text[16];
        if (have_altitude_) {
            snprintf(text, sizeof(text), "%.0f", altitude_);
        } else {
            snprintf(text, sizeof(text), "--");
        }
        lv_label_set_text(ele_value_label_, text);
    }
    if (conn_label_ != nullptr) {
        if (use_phone && !moving) {
            lv_label_set_text(conn_label_, "已暂停");
            lv_obj_set_style_text_color(conn_label_, lv_color_hex(kColAmber), 0);
        } else if (use_phone) {
            lv_label_set_text(conn_label_, "实时");
            lv_obj_set_style_text_color(conn_label_, lv_color_hex(0x34C77B), 0);
        } else {
            lv_label_set_text(conn_label_, "待数据");
            lv_obj_set_style_text_color(conn_label_, lv_color_hex(kColAmber), 0);
        }
    }

    // Riding pet: evolution, blinking, mood decay.
    int32_t level = total_m_ / kMetersPerLevel + 1;
    int stage = level >= 6 ? 2 : level >= 3 ? 1 : 0;
    if (pet_canvas_ != nullptr && stage != pet_stage_) {
        pet_stage_ = stage;
        DrawPet(false);
        if (pet_stage_label_ != nullptr) {
            lv_label_set_text(pet_stage_label_, petart::kStages[stage].name);
        }
        ShowBubble("我进化了！");
    }
    bool blink_now = (ride_sec_ % 4) == 3;
    if (blink_now != pet_blink_ && pet_canvas_ != nullptr) {
        pet_blink_ = blink_now;
        DrawPet(blink_now);
    }
    if (ride_sec_ > 0 && ride_sec_ % 60 == 0 && pet_mood_ > 0) {
        pet_mood_--;  // gets hungry slowly while riding
    }
    if (pet_level_label_ != nullptr) {
        char text[16];
        snprintf(text, sizeof(text), "Lv.%ld", (long)level);
        lv_label_set_text(pet_level_label_, text);
    }
    if (pet_dist_label_ != nullptr) {
        char text[64];
        int32_t total_x10 = total_m_ / 100;
        snprintf(text, sizeof(text), "今日 +%ld.%ld · 累计 %ld.%ld km",
                 (long)(odo_x10_ / 10), (long)(odo_x10_ % 10),
                 (long)(total_x10 / 10), (long)(total_x10 % 10));
        lv_label_set_text(pet_dist_label_, text);
    }
    if (pet_mood_bar_ != nullptr) {
        lv_bar_set_value(pet_mood_bar_, pet_mood_, LV_ANIM_ON);
    }
    if (pet_mood_label_ != nullptr) {
        char text[8];
        snprintf(text, sizeof(text), "%d%%", pet_mood_);
        lv_label_set_text(pet_mood_label_, text);
    }

    ApplySpeedLayout();

    if (ride_sec_ > 0 && ride_sec_ % 300 == 0) {
        PersistTotal();
    }
    if (ride_sec_ == 8 && current_screen_ == nullptr) {
        current_screen_ = home_screen_;
        LoadScreen(home_screen_, LV_SCR_LOAD_ANIM_MOVE_LEFT);
    }
}

// ---- Pixel pet ----------------------------------------------------------

void BikeUi::DrawPet(bool blink) {
    if (pet_canvas_ == nullptr) {
        return;
    }
    const auto& style = petart::kStages[pet_stage_];
    lv_canvas_fill_bg(pet_canvas_, lv_color_hex(kColCard), LV_OPA_COVER);
    for (int y = 0; y < petart::kH; y++) {
        const char* row = petart::kMaps[pet_stage_][y];
        for (int x = 0; x < petart::kW; x++) {
            char ch = row[x];
            if (ch == '.') {
                continue;
            }
            if (blink && (ch == 'w' || ch == 'p')) {
                ch = 'b';  // eyes closed
            }
            uint32_t color;
            switch (ch) {
                case 'd':
                    color = style.dark;
                    break;
                case 'b':
                    color = style.body;
                    break;
                case 'w':
                    color = petart::kEyeWhite;
                    break;
                case 'p':
                    color = petart::kPupil;
                    break;
                case 'a':
                    color = petart::kCheek;
                    break;
                case 'y':
                    color = petart::kGold;
                    break;
                case 'g':
                    color = petart::kWing;
                    break;
                default:
                    continue;
            }
            lv_color_t c = lv_color_hex(color);
            for (int sy = 0; sy < 4; sy++) {
                for (int sx = 0; sx < 4; sx++) {
                    lv_canvas_set_px(pet_canvas_, x * 4 + sx, y * 4 + sy, c, LV_OPA_COVER);
                }
            }
        }
    }
    lv_obj_invalidate(pet_canvas_);
}

void BikeUi::StartPetBounce() {
    if (pet_holder_ == nullptr) {
        return;
    }
    lv_anim_del(pet_holder_, (lv_anim_exec_xcb_t)lv_obj_set_y);
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, pet_holder_);
    lv_anim_set_exec_cb(&a, (lv_anim_exec_xcb_t)lv_obj_set_y);
    lv_anim_set_values(&a, pet_base_y_, pet_base_y_ - 4);
    lv_anim_set_duration(&a, 650);
    lv_anim_set_path_cb(&a, lv_anim_path_ease_in_out);
    lv_anim_set_playback_duration(&a, 650);
    lv_anim_set_repeat_count(&a, LV_ANIM_REPEAT_INFINITE);
    lv_anim_start(&a);
}

void BikeUi::BubbleHideCb(lv_timer_t* timer) {
    (void)timer;
    auto& self = GetInstance();
    self.bubble_timer_ = nullptr;
    if (self.bubble_box_ != nullptr) {
        lv_obj_add_flag(self.bubble_box_, LV_OBJ_FLAG_HIDDEN);
    }
}

void BikeUi::ShowBubble(const char* text) {
    if (bubble_box_ == nullptr) {
        return;
    }
    lv_label_set_text(bubble_label_, text);
    lv_obj_clear_flag(bubble_box_, LV_OBJ_FLAG_HIDDEN);
    if (bubble_timer_ != nullptr) {
        lv_timer_del(bubble_timer_);
    }
    bubble_timer_ = lv_timer_create(BubbleHideCb, 2200, this);
    lv_timer_set_repeat_count(bubble_timer_, 1);  // one-shot, auto-deleted
}

void BikeUi::PokePet(int mood_delta, const char* bubble_text) {
    pet_mood_ += mood_delta;
    if (pet_mood_ > 100) {
        pet_mood_ = 100;
    }
    if (pet_mood_bar_ != nullptr) {
        lv_bar_set_value(pet_mood_bar_, pet_mood_, LV_ANIM_ON);
    }
    if (pet_mood_label_ != nullptr) {
        char text[8];
        snprintf(text, sizeof(text), "%d%%", pet_mood_);
        lv_label_set_text(pet_mood_label_, text);
    }
    ShowBubble(bubble_text);

    // Happy jump on the canvas (independent of the holder's bounce anim).
    if (pet_canvas_ != nullptr) {
        lv_anim_del(pet_canvas_, (lv_anim_exec_xcb_t)lv_obj_set_y);
        int y = lv_obj_get_y(pet_canvas_);
        lv_anim_t a;
        lv_anim_init(&a);
        lv_anim_set_var(&a, pet_canvas_);
        lv_anim_set_exec_cb(&a, (lv_anim_exec_xcb_t)lv_obj_set_y);
        lv_anim_set_values(&a, y, y - 10);
        lv_anim_set_duration(&a, 160);
        lv_anim_set_path_cb(&a, lv_anim_path_ease_out);
        lv_anim_set_playback_duration(&a, 160);
        lv_anim_start(&a);
    }

    // Floating hearts (created fresh, deleted when the fade-out finishes).
    if (pet_card_ == nullptr) {
        return;
    }
    for (int i = 0; i < 3; i++) {
        lv_obj_t* heart = lv_label_create(pet_card_);
        lv_label_set_text(heart, "♥");
        lv_obj_set_style_text_font(heart, kTextFont, 0);
        lv_obj_set_style_text_color(heart, lv_color_hex(0xF0564A), 0);
        lv_obj_align(heart, LV_ALIGN_BOTTOM_LEFT, 26 + i * 26, -56);
        int base_y = lv_obj_get_y(heart);
        int base_x = lv_obj_get_x(heart);

        lv_anim_t rise;
        lv_anim_init(&rise);
        lv_anim_set_var(&rise, heart);
        lv_anim_set_exec_cb(&rise, (lv_anim_exec_xcb_t)lv_obj_set_y);
        lv_anim_set_values(&rise, base_y, base_y - 46);
        lv_anim_set_duration(&rise, 900 + i * 80);
        lv_anim_set_path_cb(&rise, lv_anim_path_ease_out);
        lv_anim_start(&rise);

        lv_anim_t fade;
        lv_anim_init(&fade);
        lv_anim_set_var(&fade, heart);
        lv_anim_set_exec_cb(&fade, HeartAnimCb);
        lv_anim_set_values(&fade, 255, 0);
        // Delete only after both the rise and fade animations have finished;
        // otherwise the opacity callback can touch a deleted object.
        lv_anim_set_duration(&fade, 1000 + i * 80);
        lv_anim_set_ready_cb(&fade, HeartReadyCb);
        lv_anim_start(&fade);
        (void)base_x;
    }
}

void BikeUi::PetTapCb(lv_event_t* event) {
    auto* self = static_cast<BikeUi*>(lv_event_get_user_data(event));
    constexpr const char* kHappy[] = {"陪我骑车!", "风好舒服~", "再快点!", "你真棒!"};
    constexpr const char* kHungry[] = {"肚子饿了…", "喂我嘛~", "想吃饭饭…"};
    uint32_t r = esp_random();
    const char* phrase =
        self->pet_mood_ >= 40 ? kHappy[r % 4] : kHungry[r % 3];
    self->PokePet(3, phrase);
}

void BikeUi::PetFeedCb(lv_event_t* event) {
    auto* self = static_cast<BikeUi*>(lv_event_get_user_data(event));
    self->PokePet(10, "好吃！谢谢你！");
}

void BikeUi::PetPlayCb(lv_event_t* event) {
    auto* self = static_cast<BikeUi*>(lv_event_get_user_data(event));
    constexpr const char* kPlay[] = {"耶！一起玩!", "追风去咯~", "好开心!"};
    uint32_t r = esp_random();
    self->PokePet(5, kPlay[r % 3]);
}

void BikeUi::HeartAnimCb(void* var, int32_t value) {
    lv_obj_set_style_opa((lv_obj_t*)var, (lv_opa_t)value, 0);
}

void BikeUi::HeartReadyCb(lv_anim_t* anim) {
    lv_obj_del((lv_obj_t*)anim->var);
}

void BikeUi::PersistTotal() {
    Settings settings("bike", true);
    settings.SetInt("total_m", total_m_);
    settings.SetInt("total_km_x10", total_m_ / 100);
    settings.SetInt("pet_mood", pet_mood_);
}

void BikeUi::TimerCb(lv_timer_t* timer) {
    // BikeUi is a singleton; lv_timer_t is an incomplete type here, so we
    // resolve the instance statically instead of through user_data.
    (void)timer;
    GetInstance().UpdateTick();
}

void BikeUi::AlertStayCb(lv_event_t* event) {
    static_cast<BikeUi*>(lv_event_get_user_data(event))->DismissAlert(false);
}

void BikeUi::AlertNavCb(lv_event_t* event) {
    static_cast<BikeUi*>(lv_event_get_user_data(event))->DismissAlert(true);
}
