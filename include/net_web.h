#pragma once
#include "settings.h"
#include "weather.h"
#include "audio_engine.h"
#include <functional>

class LoftieNetWeb {
public:
    using ChangeCallback = std::function<void(const char *toast)>;

    void begin(LoftieSettings *cfg,
               SettingsManager *store,
               WeatherService *weather,
               LoftieAudio *audio,
               ChangeCallback onSettingsChanged,
               std::function<void()> onSnoozeAlarm,
               std::function<void()> onDismissAlarm,
               std::function<bool(uint16_t &remSec)> getSnoozeStatus,
               std::function<bool()> getAlarmActive = nullptr);
    void loop();

    bool isWifiConnected() const;
    bool isApMode() const { return _apMode; }
    void getIpString(char *out, size_t n) const;

    // Trigger Wi-Fi reconnect with new credentials
    void connectWifi(const char *ssid, const char *pass);

    // Optional hook called right before an OTA firmware upload starts (ArduinoOTA or Web UI)
    void setOtaStartCallback(std::function<void()> cb) { _onOtaStart = cb; }

private:
    LoftieSettings  *_cfg     = nullptr;
    SettingsManager *_store   = nullptr;
    WeatherService  *_weather = nullptr;
    LoftieAudio     *_audio   = nullptr;
    ChangeCallback   _onChange;
    std::function<void()> _onSnooze;
    std::function<void()> _onDismiss;
    std::function<bool(uint16_t &)> _getSnooze;
    std::function<bool()> _getAlarmActive;
    std::function<void()> _onOtaStart;
    bool             _apMode = false;
    bool             _otaReady = false;
    uint32_t         _connectStart = 0;
    uint32_t         _apRetryAt    = 0;
    bool             _connecting = false;

    void startApFallback();
    void startMdnsAndOta();
    void setupRoutes();
};
