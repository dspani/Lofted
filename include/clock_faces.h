#pragma once
#include "display.h"
#include "settings.h"
#include "weather.h"
#include "airplay_raop.h"
#include <time.h>

struct ClockRenderState {
    struct tm now{};
    bool      timeValid     = false;
    bool      wifiConnected = false;
    bool      apMode        = false;
    char      ipStr[20]     = "";
    bool      alarmActive   = false;
    char      alarmLabel[24]= "";
    bool      alarmSnoozed  = false;
    uint16_t  snoozeRemSec  = 0;
    uint8_t   snoozeWakeH   = 0;
    uint8_t   snoozeWakeM   = 0;
    bool      hasNextAlarm  = false;
    uint8_t   nextAlarmH    = 0;
    uint8_t   nextAlarmM    = 0;
    float     nightlightPct = 0.0f;
    const WeatherData     *weather     = nullptr;
    const AirPlayState    *airplay     = nullptr;
    const AirPlayReceiver *airplaySrc  = nullptr;
    bool                   speakerMode = false;
    const char *toastText      = nullptr;
    uint8_t     toastLevelKind = 0; // 0=none, 1=Screen Brightness, 2=Nightlight
    uint8_t     toastLevelPct  = 0; // 0..100 (displayed as 5-bar chart)
};

class ClockFaceRenderer {
public:
    static const char *faceName(uint8_t idx);

    void render(LoftieDisplay &disp,
                LGFX_Sprite &canvas,
                const LoftieSettings &cfg,
                const ClockRenderState &st);

private:
    LGFX_Sprite _artSprite;
    bool        _artSpriteReady = false;
    bool        _artHasImage    = false;
    uint32_t    _cachedArtVer   = 0;

    void drawMinimalModern(LoftieDisplay &d, LGFX_Sprite &c, const LoftieSettings &cfg, const ClockRenderState &st);
    void drawEditorialSerif(LoftieDisplay &d, LGFX_Sprite &c, const LoftieSettings &cfg, const ClockRenderState &st);
    void drawRetroNixie(LoftieDisplay &d, LGFX_Sprite &c, const LoftieSettings &cfg, const ClockRenderState &st);
    void drawUltraDarkNight(LoftieDisplay &d, LGFX_Sprite &c, const LoftieSettings &cfg, const ClockRenderState &st);
    void drawOrbitalHorizon(LoftieDisplay &d, LGFX_Sprite &c, const LoftieSettings &cfg, const ClockRenderState &st);
    void drawLiveWeather(LoftieDisplay &d, LGFX_Sprite &c, const LoftieSettings &cfg, const ClockRenderState &st);
    void drawAnalogChrono(LoftieDisplay &d, LGFX_Sprite &c, const LoftieSettings &cfg, const ClockRenderState &st);
    void drawSpeakerMode(LoftieDisplay &d, LGFX_Sprite &c, const LoftieSettings &cfg, const ClockRenderState &st);
    void drawWeatherIcon(LoftieDisplay &d, LGFX_Sprite &c, const LoftieSettings &cfg, int cx, int cy, int wmo, bool isDay);
    void drawToast(LoftieDisplay &d, LGFX_Sprite &c, const LoftieSettings &cfg, const char *text);
    void drawLevelHud(LoftieDisplay &d, LGFX_Sprite &c, const LoftieSettings &cfg, uint8_t kind, uint8_t pct);
    void drawAlarmBanner(LoftieDisplay &d, LGFX_Sprite &c, const LoftieSettings &cfg, const ClockRenderState &st);
    void drawSnoozeBadge(LoftieDisplay &d, LGFX_Sprite &c, const LoftieSettings &cfg, const ClockRenderState &st);

    static void formatTime(const struct tm &t, bool use24h, char *hhmm, size_t n, char *ampm, size_t an);
};
