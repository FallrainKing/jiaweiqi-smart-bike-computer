#ifndef _SD_LOGGER_H_
#define _SD_LOGGER_H_

#include <cstdint>
#include <cstdio>

// Ride-track logger to the onboard MicroSD slot (SDMMC 4-bit).
// Lazily mounts the card on the first logged point and appends CSV rows:
//   sec,lat,lon,alt,speed_kmh
// One file per bike-mode session (/sdcard/ride_NNN.csv). Absent card is
// handled gracefully - logging just does nothing.
class SdLogger {
public:
    static SdLogger& GetInstance();

    void LogPoint(double lat, double lon, float alt, float speed_kmh, int ride_sec);
    void CloseRide();
    bool Available() const { return mounted_; }
    int Points() const { return points_; }

private:
    SdLogger() = default;
    bool Mount();

    bool mounted_ = false;
    FILE* file_ = nullptr;
    char filename_[48] = {0};
    int points_ = 0;
};

#endif  // _SD_LOGGER_H_
