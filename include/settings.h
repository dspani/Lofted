#pragma once
#include <Arduino.h>
#include <stdint.h>

static constexpr uint8_t MAX_ALARMS = 4;

enum ClockFaceId : uint8_t {
    FACE_MINIMAL_MODERN = 0,
    FACE_EDITORIAL_SERIF = 1,
    FACE_RETRO_NIXIE = 2,
    FACE_ULTRA_DARK_NIGHT = 3,
    FACE_ORBITAL_HORIZON = 4,
    FACE_LIVE_WEATHER = 5,
    FACE_ANALOG_CHRONO = 6,
    FACE_COUNT = 7
};

struct AlarmSlot {
    bool    enabled = false;
    uint8_t hour    = 7;   // 0..23
    uint8_t minute  = 0;   // 0..59
    uint8_t daysMask = 0x7F; // bit 0 = Sun .. bit 6 = Sat
    char    label[24] = "Wake Up";
};

struct LoftieSettings {
    uint8_t faceIndex     = FACE_MINIMAL_MODERN;
    uint8_t screenPct     = 75;   // 0=blackout, 1..20=ultra-dark, 21..100=HW 1..16
    uint8_t nightlightPct = 0;    // 0..100 (12-bit gamma PWM)
    uint8_t alarmVolume   = 65;   // 0..100
    uint8_t alarmTone     = 0;    // 0..2 (Morning Bell / Gentle Chord / Classic Chime)
    uint8_t snoozeMin     = 9;    // 1..30 minutes
    bool    sunriseFade   = true; // Slowly ramp warm nightlight when alarm goes off
    uint16_t sunriseSec   = 30;   // 5..300 seconds ramp duration
    bool    redMode       = false;
    bool    use24h        = false;
    bool    useCelsius    = false;
    uint8_t rotation      = 1;    // 0..3
    bool    autoDim       = false;
    char    wifiSsid[33]  = "";
    char    wifiPass[65]  = "";
    char    tzString[48]  = "PST8PDT,M3.2.0,M11.1.0";
    bool    wxCustomLoc   = false;
    float   wxLat         = 0.0f;
    float   wxLon         = 0.0f;
    char    wxCity[32]    = "";
    AlarmSlot alarms[MAX_ALARMS];
};

class SettingsManager {
public:
    void begin();
    void load(LoftieSettings &s);
    void save(const LoftieSettings &s);
    void saveWifi(const char *ssid, const char *pass);
    void saveAlarms(const LoftieSettings &s);
};
