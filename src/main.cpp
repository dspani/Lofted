#include <Arduino.h>
#include <Wire.h>
#include <sys/time.h>
#include <time.h>

#include "board_pins.h"
#include "settings.h"
#include "display.h"
#include "nightlight.h"
#include "io_expander.h"
#include "rtc_pcf8563.h"
#include "clock_faces.h"
#include "net_web.h"
#include "weather.h"
#include "audio_engine.h"
#include "airplay_raop.h"

static SettingsManager   g_store;
static LoftieSettings    g_cfg;
static LoftieDisplay     g_display;
static LGFX_Sprite       g_canvas(&g_display);
static WarmNightlight    g_nightlight;
static LoftieIOExpander  g_io;
static LoftieRTC         g_rtc;
static ClockFaceRenderer g_faces;
static LoftieNetWeb      g_net;
static WeatherService    g_weather;
static LoftieAudio       g_audio;
static AirPlayReceiver   g_airplay;

static bool     g_rtcPresent   = false;
static bool     g_rtcSyncedNtp = false;
static uint8_t  g_appliedRot   = 255;
static uint8_t  g_appliedNlPct = 255;
static uint32_t g_lastNlActivityMs = 0;
static uint8_t  g_lastBtns     = 0;
static bool     g_alarmActive  = false;
static char     g_alarmLabel[24] = "";
static int      g_lastAlarmMin = -1;
static bool     g_snoozed      = false;
static uint32_t g_snoozeUntil  = 0;
static uint8_t  g_snoozeWakeH  = 0;
static uint8_t  g_snoozeWakeM  = 0;

static char     g_toastBuf[48]   = "";
static uint8_t  g_toastLevelKind = 0;
static uint8_t  g_toastLevelPct  = 0;
static uint32_t g_toastUntil     = 0;
static bool     g_dirty        = true;
static bool     g_apWasConn    = false;
static bool     g_speakerView  = false;
static uint32_t g_lastApMetaV  = 0;
static uint32_t g_lastApArtV   = 0;

static void showToast(const char *msg, uint32_t ms = 2200) {
    if (!msg) return;
    g_toastLevelKind = 0;
    strlcpy(g_toastBuf, msg, sizeof(g_toastBuf));
    g_toastUntil = millis() + ms;
    g_dirty = true;
}

static void showLevelToast(uint8_t kind, uint8_t pct, uint32_t ms = 2200) {
    g_toastLevelKind = kind;
    g_toastLevelPct  = pct;
    g_toastBuf[0]    = '\0';
    g_toastUntil     = millis() + ms;
    g_dirty = true;
}

static void applyHardwareFromSettings(const char *toast = nullptr) {
    if (g_appliedRot != g_cfg.rotation) {
        g_appliedRot = g_cfg.rotation;
        g_display.setRotation(g_cfg.rotation);
        g_canvas.deleteSprite();
        g_canvas.createSprite(g_display.width(), g_display.height());
    }
    g_display.setBrightnessPercent(g_cfg.screenPct);
    if (g_appliedNlPct != g_cfg.nightlightPct) {
        uint32_t fadeMs = (g_appliedNlPct == 255) ? 0 : 650;
        g_appliedNlPct = g_cfg.nightlightPct;
        g_lastNlActivityMs = millis();
        g_nightlight.setPercent(static_cast<float>(g_cfg.nightlightPct), fadeMs);
    }
    if (!g_airplay.isConnected()) {
        g_audio.setVolumePercent(g_cfg.alarmVolume);
    }
    if (toast) {
        if (strcmp(toast, "Screen Updated") == 0) {
            showLevelToast(1, g_cfg.screenPct);
        } else if (strcmp(toast, "Nightlight Updated") == 0) {
            showLevelToast(2, g_cfg.nightlightPct);
        } else {
            showToast(toast);
        }
    }
    g_dirty = true;
}

static void seedSystemTimeFromRtc() {
    if (!g_rtcPresent) return;
    RtcDateTime dt{};
    if (!g_rtc.read(dt) || dt.oscStopped || dt.year < 2024) return;

    struct tm t{};
    t.tm_year = dt.year - 1900;
    t.tm_mon  = dt.month - 1;
    t.tm_mday = dt.day;
    t.tm_hour = dt.hour;
    t.tm_min  = dt.minute;
    t.tm_sec  = dt.second;
    time_t epoch = mktime(&t);
    struct timeval tv = { .tv_sec = epoch, .tv_usec = 0 };
    settimeofday(&tv, nullptr);
    Serial.printf("[RTC] Seeded system clock: %04u-%02u-%02u %02u:%02u:%02u\n",
                  dt.year, dt.month, dt.day, dt.hour, dt.minute, dt.second);
}

static void syncRtcFromSystemTime(const struct tm &t) {
    if (!g_rtcPresent || g_rtcSyncedNtp) return;
    if (t.tm_year + 1900 < 2024) return;

    RtcDateTime dt{};
    dt.year   = static_cast<uint16_t>(t.tm_year + 1900);
    dt.month  = static_cast<uint8_t>(t.tm_mon + 1);
    dt.day    = static_cast<uint8_t>(t.tm_mday);
    dt.hour   = static_cast<uint8_t>(t.tm_hour);
    dt.minute = static_cast<uint8_t>(t.tm_min);
    dt.second = static_cast<uint8_t>(t.tm_sec);
    if (g_rtc.write(dt)) {
        g_rtcSyncedNtp = true;
        Serial.printf("[RTC] Synced PCF8563 from NTP: %04u-%02u-%02u %02u:%02u:%02u\n",
                      dt.year, dt.month, dt.day, dt.hour, dt.minute, dt.second);
    }
}

static void triggerAlarmNow(const char *label) {
    g_alarmActive = true;
    g_snoozed     = false;
    strlcpy(g_alarmLabel, (label && label[0]) ? label : "Alarm", sizeof(g_alarmLabel));
    if (g_cfg.screenPct < 40) g_display.setBrightnessPercent(40);
    if (g_cfg.sunriseFade) {
        uint32_t fadeMs = static_cast<uint32_t>(g_cfg.sunriseSec) * 1000UL;
        g_nightlight.setPercent(80.0f, fadeMs);
    }
    g_audio.setVolumePercent(g_cfg.alarmVolume);
    g_audio.startAlarm(g_cfg.alarmTone);
    Serial.printf("[ALARM] Triggered: %s (sunriseFade=%d, %us)\n",
                  g_alarmLabel, g_cfg.sunriseFade, g_cfg.sunriseSec);
    g_dirty = true;
}

static void snoozeActiveAlarm() {
    g_alarmActive = false;
    g_audio.stop();
    g_nightlight.setPercent(static_cast<float>(g_cfg.nightlightPct), 300);
    g_display.setBrightnessPercent(g_cfg.screenPct);
    uint8_t mins = (g_cfg.snoozeMin >= 1 && g_cfg.snoozeMin <= 30) ? g_cfg.snoozeMin : 9;
    g_snoozed     = true;
    g_snoozeUntil = millis() + static_cast<uint32_t>(mins) * 60UL * 1000UL;

    struct tm t{};
    if (getLocalTime(&t, 0)) {
        int totalMin = t.tm_hour * 60 + t.tm_min + static_cast<int>(mins);
        g_snoozeWakeH = static_cast<uint8_t>((totalMin / 60) % 24);
        g_snoozeWakeM = static_cast<uint8_t>(totalMin % 60);
    }
    Serial.printf("[ALARM] Snoozed %um -> resumes %02u:%02u\n",
                  mins, g_snoozeWakeH, g_snoozeWakeM);
    char msg[24];
    snprintf(msg, sizeof(msg), "Snoozed %um", mins);
    showToast(msg);
}

static void cancelAlarmAndSnooze() {
    bool wasAlarm  = g_alarmActive;
    bool wasSnooze = g_snoozed;
    g_alarmActive  = false;
    g_snoozed      = false;
    g_audio.stop();
    g_nightlight.setPercent(static_cast<float>(g_cfg.nightlightPct), 300);
    g_display.setBrightnessPercent(g_cfg.screenPct);
    if (wasAlarm)       showToast("Alarm Dismissed");
    else if (wasSnooze) showToast("Snooze Canceled");
    else                showToast("Audio Stopped");
}

static void checkAlarms(const struct tm &t, bool timeValid) {
    // Check if snooze timer expired
    if (g_snoozed && static_cast<int32_t>(millis() - g_snoozeUntil) >= 0) {
        triggerAlarmNow(g_alarmLabel);
        return;
    }

    if (!timeValid) return;
    int minuteKey = t.tm_hour * 60 + t.tm_min;
    if (minuteKey == g_lastAlarmMin) return;

    for (uint8_t i = 0; i < MAX_ALARMS; ++i) {
        const AlarmSlot &a = g_cfg.alarms[i];
        if (!a.enabled) continue;
        bool dayMatch = (a.daysMask & (1u << t.tm_wday)) != 0;
        if (dayMatch && a.hour == t.tm_hour && a.minute == t.tm_min) {
            g_lastAlarmMin = minuteKey;
            triggerAlarmNow(a.label);
            break;
        }
    }
}

static void findNextAlarm(const struct tm &t, bool timeValid, bool &found, uint8_t &h, uint8_t &m) {
    found = false;
    if (!timeValid) {
        for (uint8_t i = 0; i < MAX_ALARMS; ++i) {
            if (g_cfg.alarms[i].enabled) {
                found = true;
                h = g_cfg.alarms[i].hour;
                m = g_cfg.alarms[i].minute;
                return;
            }
        }
        return;
    }

    int nowMin  = t.tm_hour * 60 + t.tm_min;
    int nowWday = (t.tm_wday >= 0 && t.tm_wday < 7) ? t.tm_wday : 0;
    int bestDelta = 8 * 1440;

    for (uint8_t i = 0; i < MAX_ALARMS; ++i) {
        const AlarmSlot &a = g_cfg.alarms[i];
        if (!a.enabled) continue;
        uint8_t mask = a.daysMask ? a.daysMask : 0x7F;
        int almMin = a.hour * 60 + a.minute;

        for (int d = 0; d <= 7; ++d) {
            if (d == 0 && almMin <= nowMin) continue;
            int wd = (nowWday + d) % 7;
            if ((mask & (1u << wd)) == 0) continue;
            int delta = d * 1440 + (almMin - nowMin);
            if (delta > 0 && delta < bestDelta) {
                bestDelta = delta;
                found = true;
                h = a.hour;
                m = a.minute;
            }
            break; // First valid day offset for this slot is its closest occurrence
        }
    }
}

static void renderNow() {
    ClockRenderState st{};
    st.timeValid     = getLocalTime(&st.now, 0) && (st.now.tm_year + 1900 >= 2024);
    st.wifiConnected = g_net.isWifiConnected();
    st.apMode        = g_net.isApMode();
    g_net.getIpString(st.ipStr, sizeof(st.ipStr));
    st.alarmActive   = g_alarmActive;
    strlcpy(st.alarmLabel, g_alarmLabel, sizeof(st.alarmLabel));
    st.alarmSnoozed  = g_snoozed;
    if (g_snoozed) {
        int32_t remMs = static_cast<int32_t>(g_snoozeUntil - millis());
        st.snoozeRemSec = (remMs > 0) ? static_cast<uint16_t>(remMs / 1000) : 0;
        st.snoozeWakeH  = g_snoozeWakeH;
        st.snoozeWakeM  = g_snoozeWakeM;
    }
    findNextAlarm(st.now, st.timeValid, st.hasNextAlarm, st.nextAlarmH, st.nextAlarmM);
    st.nightlightPct = g_nightlight.getTargetPercent();
    st.weather       = &g_weather.data();

    AirPlayState apState{};
    g_airplay.getState(apState);
    st.airplay       = &apState;
    st.airplaySrc    = &g_airplay;
    st.speakerMode   = g_speakerView;

    if (millis() < g_toastUntil) {
        if (g_toastLevelKind != 0) {
            st.toastLevelKind = g_toastLevelKind;
            st.toastLevelPct  = g_toastLevelPct;
        } else if (g_toastBuf[0] != '\0') {
            st.toastText = g_toastBuf;
        }
    }

    if (st.timeValid && st.wifiConnected) {
        syncRtcFromSystemTime(st.now);
    }
    checkAlarms(st.now, st.timeValid);

    g_faces.render(g_display, g_canvas, g_cfg, st);
    g_dirty = false;
}

static void printHelp() {
    Serial.println("\n=== Lofted Controls ===");
    Serial.println("  f     : Cycle clock face (Modern / Serif / Nixie / Ultra-Dark)");
    Serial.println("  b / B : Screen brightness -5% / +5% (0=blackout, 1-20=ultra-dark)");
    Serial.println("  n / N : Nightlight -5% / +5% (12-bit smooth gamma fade)");
    Serial.println("  1 / 0 : Nightlight 100% / 0%   (m = 1% ultra-low glow)");
    Serial.println("  r     : Toggle Deep Red Night Mode");
    Serial.println("  o     : Cycle display rotation (0..3)");
    Serial.println("  t     : Toggle 12h / 24h mode");
    Serial.println("  w     : Print Wi-Fi / Web UI URL");
    Serial.println("  h     : Print this help");
}

static void handleSerial() {
    while (Serial.available()) {
        int c = Serial.read();
        bool changed = false;
        char msg[40] = "";

        switch (c) {
            case 'f':
                g_cfg.faceIndex = (g_cfg.faceIndex + 1) % FACE_COUNT;
                snprintf(msg, sizeof(msg), "Face: %s", ClockFaceRenderer::faceName(g_cfg.faceIndex));
                changed = true;
                break;
            case 'b': {
                int v = static_cast<int>(g_cfg.screenPct) - 5;
                g_cfg.screenPct = static_cast<uint8_t>(v < 0 ? 0 : v);
                snprintf(msg, sizeof(msg), "Screen: %u%%%s", g_cfg.screenPct,
                         (g_cfg.screenPct > 0 && g_cfg.screenPct <= 20) ? " Ultra-Dark" : "");
                changed = true;
                break;
            }
            case 'B': {
                int v = static_cast<int>(g_cfg.screenPct) + 5;
                g_cfg.screenPct = static_cast<uint8_t>(v > 100 ? 100 : v);
                snprintf(msg, sizeof(msg), "Screen: %u%%%s", g_cfg.screenPct,
                         (g_cfg.screenPct > 0 && g_cfg.screenPct <= 20) ? " Ultra-Dark" : "");
                changed = true;
                break;
            }
            case 'n': {
                int v = static_cast<int>(g_cfg.nightlightPct) - 5;
                g_cfg.nightlightPct = static_cast<uint8_t>(v < 0 ? 0 : v);
                snprintf(msg, sizeof(msg), "Nightlight: %u%%", g_cfg.nightlightPct);
                changed = true;
                break;
            }
            case 'N': {
                int v = static_cast<int>(g_cfg.nightlightPct) + 5;
                g_cfg.nightlightPct = static_cast<uint8_t>(v > 100 ? 100 : v);
                snprintf(msg, sizeof(msg), "Nightlight: %u%%", g_cfg.nightlightPct);
                changed = true;
                break;
            }
            case '1':
                g_cfg.nightlightPct = 100;
                snprintf(msg, sizeof(msg), "Nightlight: 100%%");
                changed = true;
                break;
            case '0':
                g_cfg.nightlightPct = 0;
                snprintf(msg, sizeof(msg), "Nightlight: OFF");
                changed = true;
                break;
            case 'm':
                g_cfg.nightlightPct = 1;
                snprintf(msg, sizeof(msg), "Nightlight: 1%% Glow");
                changed = true;
                break;
            case 'r':
                g_cfg.redMode = !g_cfg.redMode;
                snprintf(msg, sizeof(msg), "Red Mode: %s", g_cfg.redMode ? "ON" : "OFF");
                changed = true;
                break;
            case 'o':
                g_cfg.rotation = (g_cfg.rotation + 1) & 3;
                snprintf(msg, sizeof(msg), "Rotation: %u", g_cfg.rotation);
                changed = true;
                break;
            case 't':
                g_cfg.use24h = !g_cfg.use24h;
                snprintf(msg, sizeof(msg), "Format: %s", g_cfg.use24h ? "24H" : "12H");
                changed = true;
                break;
            case 's':
                g_audio.setVolumePercent(g_cfg.alarmVolume);
                g_audio.playTestChime(g_cfg.alarmTone);
                showToast("Playing Test Chime");
                break;
            case 'w': {
                char ip[24];
                g_net.getIpString(ip, sizeof(ip));
                Serial.printf("[WEB] http://lofted.local  (IP: %s, AP=%d)\n", ip, g_net.isApMode());
                break;
            }
            case 'h':
            case '?':
                printHelp();
                break;
            default:
                break;
        }

        if (changed) {
            g_store.save(g_cfg);
            applyHardwareFromSettings(msg[0] ? msg : nullptr);
            Serial.printf("[UI] %s\n", msg);
        }
    }
}

void setup() {
    Serial.begin(115200);
    delay(250);
    Serial.println("\n=== Lofted Firmware ===");

    g_store.begin();
    g_store.load(g_cfg);
    g_cfg.nightlightPct = 0; // Always boot with nightlight off

    // ADC1 sensors
    analogReadResolution(12);
    analogSetPinAttenuation(LoftiePins::ADC_SENSOR_0, ADC_6db);
    analogSetPinAttenuation(LoftiePins::ADC_SENSOR_1, ADC_6db);

    // I2C0: init PCA9555 FIRST to mute HT8691R speaker amp (P1.3 = LOW)
    Wire.begin(LoftiePins::I2C_SDA, LoftiePins::I2C_SCL, LoftiePins::I2C_FREQ_HZ);
    Serial.printf("[PCA9555] init (amp muted): %s\n", g_io.begin() ? "OK" : "FAIL");

    // Apply saved timezone BEFORE seeding from PCF8563 RTC so mktime() uses local TZ (not UTC)
    if (g_cfg.tzString[0] != '\0') {
        setenv("TZ", g_cfg.tzString, 1);
        tzset();
    }
    g_rtcPresent = g_rtc.begin();
    Serial.printf("[PCF8563] init: %s\n", g_rtcPresent ? "OK" : "FAIL");
    seedSystemTimeFromRtc();

    // Warm nightlight, Audio (NPCA110B + I2S0), & Display
    g_nightlight.begin();
    Serial.printf("[AUDIO] NPCA110B + I2S0 init: %s\n", g_audio.begin(&g_io) ? "OK" : "FAIL");
    g_display.begin();
    g_canvas.setColorDepth(16);
    g_canvas.setPsram(true);
    applyHardwareFromSettings();

    // Weather custom location from NVS (if set)
    if (g_cfg.wxCustomLoc) {
        g_weather.setCustomLocation(g_cfg.wxLat, g_cfg.wxLon, g_cfg.wxCity);
    }

    // Wi-Fi, NTP, Local Web UI & Wireless OTA
    g_net.begin(&g_cfg, &g_store, &g_weather, &g_audio,
        [](const char *toast) {
            applyHardwareFromSettings(toast);
        },
        []() {
            snoozeActiveAlarm();
        },
        []() {
            cancelAlarmAndSnooze();
        },
        [](uint16_t &remSec) -> bool {
            if (!g_snoozed) { remSec = 0; return false; }
            int32_t remMs = static_cast<int32_t>(g_snoozeUntil - millis());
            remSec = (remMs > 0) ? static_cast<uint16_t>(remMs / 1000) : 0;
            return true;
        },
        []() -> bool {
            return g_alarmActive;
        }
    );

    // AirPlay 1 (RAOP) wireless speaker — start after Display & Wi-Fi/lwIP are initialized
    g_net.setOtaStartCallback([]() {
        g_airplay.pauseForOta();
        g_audio.stop();
    });
    if (g_airplay.begin("Lofted", [](uint8_t pct) {
            g_audio.setVolumePercent(pct);
            g_dirty = true;
        })) {
        g_audio.setStreamSource([](int16_t *out, size_t frames, void *ctx) -> bool {
            return static_cast<AirPlayReceiver *>(ctx)->readStereo48k(out, frames);
        }, &g_airplay);
    }

    printHelp();
    renderNow();
}

void loop() {
    g_nightlight.update();
    g_audio.loop();
    g_net.loop();
    g_airplay.loop();
    g_weather.loop(g_net.isWifiConnected());
    handleSerial();

    // Auto-enter Speaker Mode when AirPlay connects, restore clock face on disconnect
    bool apConn = g_airplay.isConnected();
    if (apConn != g_apWasConn) {
        g_apWasConn   = apConn;
        g_speakerView = apConn;
        g_dirty = true;
    }
    if (apConn) {
        AirPlayState apNow{};
        g_airplay.getState(apNow);
        if (apNow.metaVersion != g_lastApMetaV || apNow.artVersion != g_lastApArtV) {
            g_lastApMetaV = apNow.metaVersion;
            g_lastApArtV  = apNow.artVersion;
            g_dirty = true;
        }
    }

    // Poll PCA9555 top buttons every 35 ms
    static uint32_t lastBtnPoll = 0;
    if (millis() - lastBtnPoll >= 35) {
        lastBtnPoll = millis();
        uint8_t btns = g_io.readButtonsPressed();
        uint8_t newlyPressed = btns & ~g_lastBtns;
        if (newlyPressed) {
            Serial.printf("[BTN] Pressed bitmask: 0x%X (raw=0x%X)\n", newlyPressed, btns);
            if (g_alarmActive) {
                if (newlyPressed & 0x01) {
                    snoozeActiveAlarm();
                } else {
                    cancelAlarmAndSnooze();
                }
            } else if (g_snoozed && (newlyPressed & 0x08)) {
                cancelAlarmAndSnooze();
            } else if (newlyPressed & 0x01) {
                if (g_airplay.isConnected()) {
                    g_speakerView = !g_speakerView;
                    showToast(g_speakerView ? "Speaker Mode" : ClockFaceRenderer::faceName(g_cfg.faceIndex));
                } else {
                    g_cfg.faceIndex = (g_cfg.faceIndex + 1) % FACE_COUNT;
                    g_store.save(g_cfg);
                    showToast(ClockFaceRenderer::faceName(g_cfg.faceIndex));
                }
            } else if (newlyPressed & 0x02) {
                if (g_cfg.nightlightPct > 0 && (millis() - g_lastNlActivityMs >= 30000UL)) {
                    g_cfg.nightlightPct = 0;
                } else {
                    int v = (g_cfg.nightlightPct >= 100) ? 0 : ((static_cast<int>(g_cfg.nightlightPct) / 20) + 1) * 20;
                    g_cfg.nightlightPct = (v > 100) ? 100 : static_cast<uint8_t>(v);
                }
                g_store.save(g_cfg);
                applyHardwareFromSettings();
                showLevelToast(2, g_cfg.nightlightPct);
            } else if (newlyPressed & 0x04) {
                int v = (g_cfg.screenPct >= 100) ? 0 : ((static_cast<int>(g_cfg.screenPct) / 20) + 1) * 20;
                g_cfg.screenPct = (v > 100) ? 100 : static_cast<uint8_t>(v);
                g_store.save(g_cfg);
                applyHardwareFromSettings();
                showLevelToast(1, g_cfg.screenPct);
            } else if (newlyPressed & 0x08) {
                g_cfg.redMode = !g_cfg.redMode;
                g_store.save(g_cfg);
                applyHardwareFromSettings(g_cfg.redMode ? "Red Mode ON" : "Red Mode OFF");
            }
        }
        g_lastBtns = btns;
    }

    // Clear expired toast
    static bool toastWasVisible = false;
    bool toastNow = (millis() < g_toastUntil && (g_toastLevelKind != 0 || g_toastBuf[0] != '\0'));
    if (toastWasVisible && !toastNow) g_dirty = true;
    toastWasVisible = toastNow;

    // Smooth 15 FPS animation on Live Weather face, 2 Hz on other faces
    static uint32_t lastSecDraw = 0;
    uint32_t interval = (g_cfg.faceIndex == FACE_LIVE_WEATHER) ? 65 : 500;
    if (g_dirty || millis() - lastSecDraw >= interval) {
        lastSecDraw = millis();
        renderNow();
    }
}
