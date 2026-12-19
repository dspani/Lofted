#include "settings.h"
#include <Preferences.h>
#include <string.h>

static Preferences g_prefs;

void SettingsManager::begin() {
    // Preferences opens/closes cleanly per operation
}

void SettingsManager::load(LoftieSettings &s) {
    if (!g_prefs.begin("loftie", true)) {
        return; // First boot, keep defaults
    }

    s.faceIndex     = g_prefs.getUChar("face", FACE_MINIMAL_MODERN);
    if (s.faceIndex >= FACE_COUNT) s.faceIndex = FACE_MINIMAL_MODERN;
    s.screenPct     = g_prefs.getUChar("scrPct", 75);
    s.nightlightPct = g_prefs.getUChar("nlPct", 0);
    s.alarmVolume   = g_prefs.getUChar("almVol", 65);
    s.alarmTone     = g_prefs.getUChar("almTone", 0) % 3;
    s.snoozeMin     = g_prefs.getUChar("snzMin", 9);
    if (s.snoozeMin < 1 || s.snoozeMin > 30) s.snoozeMin = 9;
    s.sunriseFade   = g_prefs.getBool("sunFade", true);
    s.sunriseSec    = g_prefs.getUShort("sunSec", 30);
    if (s.sunriseSec < 5 || s.sunriseSec > 300) s.sunriseSec = 30;
    s.redMode       = g_prefs.getBool("red", false);
    s.use24h        = g_prefs.getBool("use24h", false);
    s.useCelsius    = g_prefs.getBool("useC", false);
    s.rotation      = g_prefs.getUChar("rot", 1) & 3;
    s.autoDim       = g_prefs.getBool("autoDim", false);

    String ssid = g_prefs.getString("ssid", "");
    String pass = g_prefs.getString("pass", "");
    String tz   = g_prefs.getString("tz", "PST8PDT,M3.2.0,M11.1.0");
    strlcpy(s.wifiSsid, ssid.c_str(), sizeof(s.wifiSsid));
    strlcpy(s.wifiPass, pass.c_str(), sizeof(s.wifiPass));
    strlcpy(s.tzString, tz.c_str(), sizeof(s.tzString));

    s.wxCustomLoc = g_prefs.getBool("wxCust", false);
    s.wxLat       = g_prefs.getFloat("wxLat", 0.0f);
    s.wxLon       = g_prefs.getFloat("wxLon", 0.0f);
    String wxc    = g_prefs.getString("wxCity", "");
    strlcpy(s.wxCity, wxc.c_str(), sizeof(s.wxCity));

    for (uint8_t i = 0; i < MAX_ALARMS; ++i) {
        char key[16];
        snprintf(key, sizeof(key), "alm%u", i);
        if (g_prefs.getBytesLength(key) == sizeof(AlarmSlot)) {
            g_prefs.getBytes(key, &s.alarms[i], sizeof(AlarmSlot));
        } else {
            s.alarms[i] = AlarmSlot{};
            if (i == 0) {
                s.alarms[i].hour = 7;
                s.alarms[i].minute = 0;
                strlcpy(s.alarms[i].label, "Morning", sizeof(s.alarms[i].label));
            } else {
                snprintf(s.alarms[i].label, sizeof(s.alarms[i].label), "Alarm %u", i + 1);
            }
        }
    }

    g_prefs.end();
}

void SettingsManager::save(const LoftieSettings &s) {
    if (!g_prefs.begin("loftie", false)) return;
    g_prefs.putUChar("face", s.faceIndex);
    g_prefs.putUChar("scrPct", s.screenPct);
    g_prefs.putUChar("nlPct", s.nightlightPct);
    g_prefs.putUChar("almVol", s.alarmVolume);
    g_prefs.putUChar("almTone", s.alarmTone);
    g_prefs.putUChar("snzMin", s.snoozeMin);
    g_prefs.putBool("sunFade", s.sunriseFade);
    g_prefs.putUShort("sunSec", s.sunriseSec);
    g_prefs.putBool("red", s.redMode);
    g_prefs.putBool("use24h", s.use24h);
    g_prefs.putBool("useC", s.useCelsius);
    g_prefs.putUChar("rot", s.rotation & 3);
    g_prefs.putBool("autoDim", s.autoDim);
    g_prefs.putString("tz", s.tzString);
    g_prefs.putBool("wxCust", s.wxCustomLoc);
    g_prefs.putFloat("wxLat", s.wxLat);
    g_prefs.putFloat("wxLon", s.wxLon);
    g_prefs.putString("wxCity", s.wxCity);
    g_prefs.end();
}

void SettingsManager::saveWifi(const char *ssid, const char *pass) {
    if (!g_prefs.begin("loftie", false)) return;
    g_prefs.putString("ssid", ssid ? ssid : "");
    g_prefs.putString("pass", pass ? pass : "");
    g_prefs.end();
}

void SettingsManager::saveAlarms(const LoftieSettings &s) {
    if (!g_prefs.begin("loftie", false)) return;
    for (uint8_t i = 0; i < MAX_ALARMS; ++i) {
        char key[16];
        snprintf(key, sizeof(key), "alm%u", i);
        g_prefs.putBytes(key, &s.alarms[i], sizeof(AlarmSlot));
    }
    g_prefs.end();
}
