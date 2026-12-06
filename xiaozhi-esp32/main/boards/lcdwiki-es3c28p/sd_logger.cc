#include "sd_logger.h"

#include <cstdio>
#include <sys/stat.h>
#include <driver/gpio.h>
#include <driver/sdmmc_host.h>
#include <esp_log.h>
#include <esp_timer.h>
#include <esp_vfs_fat.h>
#include <sdmmc_cmd.h>

#define TAG "SdLogger"

// ES3C28P MicroSD slot pins (SDMMC 4-bit, see es3c28p-pinmap.md).
constexpr gpio_num_t kPinClk = GPIO_NUM_38;
constexpr gpio_num_t kPinCmd = GPIO_NUM_40;
constexpr gpio_num_t kPinD0 = GPIO_NUM_39;
constexpr gpio_num_t kPinD1 = GPIO_NUM_41;
constexpr gpio_num_t kPinD2 = GPIO_NUM_48;
constexpr gpio_num_t kPinD3 = GPIO_NUM_47;

SdLogger& SdLogger::GetInstance() {
    static SdLogger instance;
    return instance;
}

bool SdLogger::Available() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return mounted_;
}

int SdLogger::Points() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return points_;
}

bool SdLogger::Mount() {
    if (mounted_) {
        return true;
    }
    const int64_t now_us = esp_timer_get_time();
    if (now_us < next_mount_retry_us_) {
        return false;
    }

    sdmmc_slot_config_t slot = SDMMC_SLOT_CONFIG_DEFAULT();
    slot.clk = kPinClk;
    slot.cmd = kPinCmd;
    slot.d0 = kPinD0;
    slot.d1 = kPinD1;
    slot.d2 = kPinD2;
    slot.d3 = kPinD3;
    slot.width = 4;
    // Non-IOMUX pins need internal pull-ups.
    gpio_set_pull_mode(kPinCmd, GPIO_PULLUP_ONLY);
    gpio_set_pull_mode(kPinD0, GPIO_PULLUP_ONLY);
    gpio_set_pull_mode(kPinD1, GPIO_PULLUP_ONLY);
    gpio_set_pull_mode(kPinD2, GPIO_PULLUP_ONLY);
    gpio_set_pull_mode(kPinD3, GPIO_PULLUP_ONLY);

    sdmmc_host_t host = SDMMC_HOST_DEFAULT();
    host.max_freq_khz = SDMMC_FREQ_DEFAULT;  // 20 MHz, safe for wiring

    esp_vfs_fat_sdmmc_mount_config_t mount_cfg = {
        .format_if_mount_failed = false,
        .max_files = 2,
    };
    sdmmc_card_t* card = nullptr;
    esp_err_t err = esp_vfs_fat_sdmmc_mount("/sdcard", &host, &slot, &mount_cfg, &card);
    if (err != ESP_OK) {
        // Retry periodically so a card inserted later starts working without
        // hammering the SDMMC driver on every 3-second GPS message.
        next_mount_retry_us_ = now_us + 60LL * 1000 * 1000;
        ESP_LOGW(TAG, "SD mount failed (%s) - ride logging disabled", esp_err_to_name(err));
        return false;
    }
    sdmmc_card_print_info(stdout, card);
    mounted_ = true;
    ESP_LOGI(TAG, "SD mounted, ride logging ready");
    return true;
}

void SdLogger::LogPoint(double lat, double lon, float alt, float speed_kmh, int ride_sec) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!Mount() || file_ == nullptr) {
        if (mounted_ && file_ == nullptr) {
            // Find the next free ride file index.
            int idx = 1;
            char path[48];
            struct stat st;
            do {
                snprintf(path, sizeof(path), "/sdcard/ride_%03d.csv", idx);
                if (stat(path, &st) != 0) {
                    break;
                }
                idx++;
            } while (idx < 1000);
            file_ = fopen(path, "w");
            if (file_ == nullptr) {
                ESP_LOGW(TAG, "Cannot open %s", path);
                return;
            }
            snprintf(filename_, sizeof(filename_), "%s", path);
            fprintf(file_, "sec,lat,lon,alt,speed_kmh\n");
            points_ = 0;
            ESP_LOGI(TAG, "Ride log started: %s", path);
        } else {
            return;
        }
    }
    fprintf(file_, "%d,%.6f,%.6f,%.1f,%.1f\n", ride_sec, lat, lon, alt, speed_kmh);
    fflush(file_);  // survive sudden unplug
    points_++;
    if (points_ % 20 == 0) {
        ESP_LOGI(TAG, "%d points logged to %s", points_, filename_);
    }
}

void SdLogger::CloseRide() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (file_ != nullptr) {
        fclose(file_);
        file_ = nullptr;
        ESP_LOGI(TAG, "Ride log closed: %s (%d points)", filename_, points_);
    }
}
