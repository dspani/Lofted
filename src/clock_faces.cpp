#include "clock_faces.h"
#include <math.h>
#include <stdio.h>

static const char *kDaysShort[]   = {"SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"};
static const char *kMonthsShort[] = {"JAN", "FEB", "MAR", "APR", "MAY", "JUN",
                                     "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"};
static const char *kDaysFull[]    = {"Sunday", "Monday", "Tuesday", "Wednesday",
                                     "Thursday", "Friday", "Saturday"};
static const char *kMonthsFull[]  = {"January", "February", "March", "April", "May", "June",
                                     "July", "August", "September", "October", "November", "December"};

const char *ClockFaceRenderer::faceName(uint8_t idx) {
    switch (idx) {
        case FACE_MINIMAL_MODERN:   return "Minimal Modern";
        case FACE_EDITORIAL_SERIF:  return "Editorial Serif";
        case FACE_RETRO_NIXIE:      return "Retro Nixie";
        case FACE_ULTRA_DARK_NIGHT: return "Ultra-Dark Night";
        case FACE_ORBITAL_HORIZON:  return "Orbital Horizon";
        case FACE_LIVE_WEATHER:     return "Live Weather";
        case FACE_ANALOG_CHRONO:    return "Analog Chrono";
        default:                    return "Minimal Modern";
    }
}

void ClockFaceRenderer::formatTime(const struct tm &t, bool use24h,
                                   char *hhmm, size_t n, char *ampm, size_t an) {
    int h = t.tm_hour;
    if (use24h) {
        snprintf(hhmm, n, "%02d:%02d", h, t.tm_min);
        ampm[0] = '\0';
    } else {
        bool pm = (h >= 12);
        int h12 = h % 12;
        if (h12 == 0) h12 = 12;
        snprintf(hhmm, n, "%d:%02d", h12, t.tm_min);
        snprintf(ampm, an, "%s", pm ? "PM" : "AM");
    }
}

void ClockFaceRenderer::render(LoftieDisplay &disp,
                               LGFX_Sprite &canvas,
                               const LoftieSettings &cfg,
                               const ClockRenderState &st) {
    if (cfg.screenPct == 0) {
        return; // True hardware blackout
    }

    canvas.fillSprite(TFT_BLACK);

    switch (cfg.faceIndex) {
        case FACE_EDITORIAL_SERIF:
            drawEditorialSerif(disp, canvas, cfg, st);
            break;
        case FACE_RETRO_NIXIE:
            drawRetroNixie(disp, canvas, cfg, st);
            break;
        case FACE_ULTRA_DARK_NIGHT:
            drawUltraDarkNight(disp, canvas, cfg, st);
            break;
        case FACE_ORBITAL_HORIZON:
            drawOrbitalHorizon(disp, canvas, cfg, st);
            break;
        case FACE_LIVE_WEATHER:
            drawLiveWeather(disp, canvas, cfg, st);
            break;
        case FACE_ANALOG_CHRONO:
            drawAnalogChrono(disp, canvas, cfg, st);
            break;
        case FACE_MINIMAL_MODERN:
        default:
            drawMinimalModern(disp, canvas, cfg, st);
            break;
    }

    if (st.alarmActive) {
        drawAlarmBanner(disp, canvas, cfg, st);
    } else if (st.alarmSnoozed) {
        drawSnoozeBadge(disp, canvas, cfg, st);
    }
    if (st.toastText && st.toastText[0] != '\0') {
        drawToast(disp, canvas, cfg, st.toastText);
    }

    canvas.pushSprite(0, 0);
}

void ClockFaceRenderer::drawMinimalModern(LoftieDisplay &d, LGFX_Sprite &c,
                                          const LoftieSettings &cfg, const ClockRenderState &st) {
    int w = c.width();
    int h = c.height();

    uint16_t colMain   = cfg.redMode ? d.scaledColor(245, 24, 16) : d.scaledColor(250, 247, 240);
    uint16_t colAccent = cfg.redMode ? d.scaledColor(175, 18, 12) : d.scaledColor(255, 186, 102);
    uint16_t colMuted  = cfg.redMode ? d.scaledColor(95, 12, 8)   : d.scaledColor(118, 124, 138);
    uint16_t colPill   = cfg.redMode ? d.scaledColor(38, 6, 4)    : d.scaledColor(28, 30, 36);

    // Top status bar: next alarm pill (left) + Wi-Fi / AP / Nightlight (right)
    c.setFont(&fonts::Font2);
    if (st.hasNextAlarm) {
        char almBuf[24];
        if (cfg.use24h) {
            snprintf(almBuf, sizeof(almBuf), "ALM %02u:%02u", st.nextAlarmH, st.nextAlarmM);
        } else {
            uint8_t h12 = st.nextAlarmH % 12;
            if (h12 == 0) h12 = 12;
            snprintf(almBuf, sizeof(almBuf), "ALM %u:%02u%s", h12, st.nextAlarmM, st.nextAlarmH >= 12 ? "p" : "a");
        }
        int pw = c.textWidth(almBuf) + 16;
        c.fillRoundRect(12, 10, pw, 22, 11, colPill);
        c.setTextDatum(ML_DATUM);
        c.setTextColor(colAccent);
        c.drawString(almBuf, 20, 21);
    }

    c.setTextDatum(MR_DATUM);
    c.setTextColor(colMuted);
    if (st.apMode) {
        c.drawString("AP: Lofted-Clock", w - 12, 21);
    } else if (st.nightlightPct >= 0.5f) {
        char nlBuf[20];
        snprintf(nlBuf, sizeof(nlBuf), "NL %.0f%%", st.nightlightPct);
        c.drawString(nlBuf, w - 12, 21);
    } else if (st.wifiConnected) {
        c.fillCircle(w - 16, 21, 3, colMuted);
    }

    // Main time
    char hhmm[12], ampm[4];
    formatTime(st.now, cfg.use24h, hhmm, sizeof(hhmm), ampm, sizeof(ampm));

    c.setTextDatum(MC_DATUM);
    c.setFont(w >= 300 ? &fonts::DejaVu72 : &fonts::DejaVu56);
    c.setTextColor(colMain);
    c.drawString(hhmm, w / 2, h / 2 - 6);

    // Date + AM/PM row
    char dateBuf[36];
    if (st.timeValid) {
        int wd = (st.now.tm_wday >= 0 && st.now.tm_wday < 7) ? st.now.tm_wday : 0;
        int mo = (st.now.tm_mon >= 0 && st.now.tm_mon < 12) ? st.now.tm_mon : 0;
        if (ampm[0]) {
            snprintf(dateBuf, sizeof(dateBuf), "%s  |  %s %s %d", ampm, kDaysShort[wd], kMonthsShort[mo], st.now.tm_mday);
        } else {
            snprintf(dateBuf, sizeof(dateBuf), "%s  %s %d", kDaysShort[wd], kMonthsShort[mo], st.now.tm_mday);
        }
    } else {
        snprintf(dateBuf, sizeof(dateBuf), "Syncing time...");
    }

    c.setFont(&fonts::Font2);
    c.setTextColor(colAccent);
    c.drawString(dateBuf, w / 2, h / 2 + 50);
}

void ClockFaceRenderer::drawEditorialSerif(LoftieDisplay &d, LGFX_Sprite &c,
                                           const LoftieSettings &cfg, const ClockRenderState &st) {
    int w = c.width();
    int h = c.height();

    uint16_t colMain   = cfg.redMode ? d.scaledColor(235, 22, 14) : d.scaledColor(255, 244, 224);
    uint16_t colGold   = cfg.redMode ? d.scaledColor(150, 16, 10) : d.scaledColor(224, 178, 104);
    uint16_t colRule   = cfg.redMode ? d.scaledColor(75, 10, 8)   : d.scaledColor(92, 74, 48);

    char hhmm[12], ampm[4];
    formatTime(st.now, cfg.use24h, hhmm, sizeof(hhmm), ampm, sizeof(ampm));

    // Classic serif time
    c.setTextDatum(MC_DATUM);
    c.setFont(&fonts::FreeSerifBold24pt7b);
    c.setTextSize(w >= 300 ? 1.65f : 1.35f);
    c.setTextColor(colMain);
    c.drawString(hhmm, w / 2, h / 2 - 20);
    c.setTextSize(1.0f);

    // Subtle hairline divider
    int ruleW = (w * 58) / 100;
    c.drawFastHLine((w - ruleW) / 2, h / 2 + 26, ruleW, colRule);

    // Full editorial date
    char dateBuf[40];
    if (st.timeValid) {
        int wd = (st.now.tm_wday >= 0 && st.now.tm_wday < 7) ? st.now.tm_wday : 0;
        int mo = (st.now.tm_mon >= 0 && st.now.tm_mon < 12) ? st.now.tm_mon : 0;
        snprintf(dateBuf, sizeof(dateBuf), "%s, %s %d", kDaysFull[wd], kMonthsFull[mo], st.now.tm_mday);
    } else {
        snprintf(dateBuf, sizeof(dateBuf), "Awaiting NTP Sync");
    }

    c.setFont(&fonts::FreeSerif12pt7b);
    c.setTextColor(colGold);
    c.drawString(dateBuf, w / 2, h / 2 + 52);

    // Subtle AM/PM or alarm cue at top center
    c.setFont(&fonts::Font2);
    c.setTextColor(colGold);
    if (st.hasNextAlarm) {
        char topBuf[32];
        snprintf(topBuf, sizeof(topBuf), "%s  -  ALARM %02u:%02u",
                 ampm[0] ? ampm : "24H", st.nextAlarmH, st.nextAlarmM);
        c.drawString(topBuf, w / 2, 18);
    } else if (ampm[0]) {
        c.drawString(ampm, w / 2, 18);
    }
}

void ClockFaceRenderer::drawRetroNixie(LoftieDisplay &d, LGFX_Sprite &c,
                                       const LoftieSettings &cfg, const ClockRenderState &st) {
    int w = c.width();
    int h = c.height();

    // Warm Nixie tube orange-amber (or deep crimson in red mode)
    uint16_t colGlow  = cfg.redMode ? d.scaledColor(240, 20, 12) : d.scaledColor(255, 118, 24);
    uint16_t colGhost = cfg.redMode ? d.scaledColor(24, 4, 2)    : d.scaledColor(28, 12, 4);
    uint16_t colSub   = cfg.redMode ? d.scaledColor(140, 14, 10) : d.scaledColor(196, 92, 22);

    char hhmm[12], ampm[4];
    formatTime(st.now, cfg.use24h, hhmm, sizeof(hhmm), ampm, sizeof(ampm));

    c.setTextDatum(MC_DATUM);
    c.setFont(w >= 300 ? &fonts::Font8 : &fonts::Font7);

    // Subtle ghosted "88:88" unlit tube segments
    c.setTextColor(colGhost);
    c.drawString("88:88", w / 2, h / 2 - 8);

    // Lit Nixie digits
    c.setTextColor(colGlow);
    c.drawString(hhmm, w / 2, h / 2 - 8);

    // Seconds + AM/PM + alarm indicator
    char subBuf[32];
    if (st.timeValid) {
        snprintf(subBuf, sizeof(subBuf), ":%02d  %s%s",
                 st.now.tm_sec, ampm, st.hasNextAlarm ? "  [ALM]" : "");
    } else {
        snprintf(subBuf, sizeof(subBuf), "OFFLINE");
    }
    c.setFont(&fonts::Orbitron_Light_24);
    c.setTextColor(colSub);
    c.drawString(subBuf, w / 2, h / 2 + 58);
}

void ClockFaceRenderer::drawUltraDarkNight(LoftieDisplay &d, LGFX_Sprite &c,
                                           const LoftieSettings &cfg, const ClockRenderState &st) {
    int w = c.width();
    int h = c.height();

    // Intentionally ultra-minimal & low-luminance deep red (or dim warm amber if redMode off)
    uint16_t colNight = cfg.redMode
        ? d.scaledColor(165, 12, 8)
        : d.scaledColor(175, 42, 14);

    char hhmm[12], ampm[4];
    formatTime(st.now, cfg.use24h, hhmm, sizeof(hhmm), ampm, sizeof(ampm));

    c.setTextDatum(MC_DATUM);
    c.setFont(&fonts::DejaVu56);
    c.setTextColor(colNight);
    c.drawString(hhmm, w / 2, h / 2);

    // Single tiny dot if an alarm is armed
    if (st.hasNextAlarm) {
        c.fillCircle(w / 2, h / 2 + 46, 3, colNight);
    }
}

void ClockFaceRenderer::drawOrbitalHorizon(LoftieDisplay &d, LGFX_Sprite &c,
                                           const LoftieSettings &cfg, const ClockRenderState &st) {
    int w = c.width();
    int h = c.height();
    int cx = w / 2;
    int cy = h - 38; // Anchor celestial arc near lower horizon
    int r  = (w < h ? w : h) * 62 / 100;
    if (cy - r < 18) r = cy - 18;

    // Determine time-of-day palette (dawn / day / dusk / night)
    float hourF = st.timeValid
        ? (st.now.tm_hour + st.now.tm_min / 60.0f)
        : 22.5f;
    bool isDay = (hourF >= 6.0f && hourF < 18.0f);

    uint8_t skyR, skyG, skyB;
    uint8_t orbR, orbG, orbB;
    uint8_t accR, accG, accB;
    if (cfg.redMode) {
        skyR = 55;  skyG = 6;   skyB = 4;
        orbR = 230; orbG = 28;  orbB = 18;
        accR = 175; accG = 18;  accB = 12;
    } else if (hourF >= 5.5f && hourF < 8.5f) {
        // Warm Sunrise Coral/Amber
        skyR = 88;  skyG = 42;  skyB = 34;
        orbR = 255; orbG = 168; orbB = 72;
        accR = 255; accG = 140; accB = 96;
    } else if (hourF >= 8.5f && hourF < 17.5f) {
        // Clear Golden-Cyan Day
        skyR = 26;  skyG = 58;  skyB = 88;
        orbR = 255; orbG = 222; orbB = 112;
        accR = 120; accG = 210; accB = 255;
    } else if (hourF >= 17.5f && hourF < 20.5f) {
        // Sunset Violet-Tangerine
        skyR = 76;  skyG = 28;  skyB = 64;
        orbR = 255; orbG = 112; orbB = 64;
        accR = 240; accG = 128; accB = 188;
    } else {
        // Deep Midnight Indigo & Silver Moon
        skyR = 22;  skyG = 28;  skyB = 68;
        orbR = 228; orbG = 236; orbB = 255;
        accR = 136; accG = 160; accB = 255;
    }

    uint16_t colArcBg   = d.scaledColor(skyR, skyG, skyB);
    uint16_t colOrb     = d.scaledColor(orbR, orbG, orbB);
    uint16_t colOrbHalo = d.scaledColor(orbR / 3, orbG / 3, orbB / 3);
    uint16_t colAccent  = d.scaledColor(accR, accG, accB);
    uint16_t colMain    = cfg.redMode ? d.scaledColor(245, 24, 16) : d.scaledColor(250, 248, 244);
    uint16_t colMuted   = cfg.redMode ? d.scaledColor(96, 12, 8)   : d.scaledColor(126, 134, 152);

    // Subtle twinkling starfield at night (deterministic positions)
    if (!isDay) {
        static const uint8_t kStars[][2] = {
            {12,14}, {28,28}, {46,12}, {68,22}, {88,16},
            {18,46}, {82,40}, {34,18}, {60,10}, {92,30},
            {8,32},  {76,12}
        };
        uint32_t phase = millis() / 900;
        for (size_t i = 0; i < sizeof(kStars) / sizeof(kStars[0]); ++i) {
            int sx = (kStars[i][0] * w) / 100;
            int sy = (kStars[i][1] * h) / 100;
            bool bright = ((phase + i * 3) % 5) == 0;
            uint8_t br = bright ? 190 : 85;
            uint16_t sc = cfg.redMode ? d.scaledColor(br, 14, 10) : d.scaledColor(br, br, br + 25 > 255 ? 255 : br + 25);
            c.fillCircle(sx, sy, bright ? 1 : 0, sc);
            if (!bright) c.drawPixel(sx, sy, sc);
        }
    }

    // Horizon baseline + outer celestial arc (195 deg -> 345 deg)
    c.drawFastHLine(16, cy, w - 32, colArcBg);
    c.drawArc(cx, cy, r + 1, r - 1, 195, 345, colArcBg);

    // Live 60-second luminous progress arc along the horizon rim
    float secFrac = st.timeValid ? (st.now.tm_sec / 60.0f) : ((millis() / 1000 % 60) / 60.0f);
    float secEndAngle = 195.0f + secFrac * 150.0f;
    if (secEndAngle > 196.0f) {
        c.drawArc(cx, cy, r + 1, r - 1, 195, secEndAngle, colAccent);
    }

    // Celestial body position along the 12-hour arc (6:00->18:00 day, 18:00->6:00 night)
    float phase12 = isDay
        ? (hourF - 6.0f) / 12.0f
        : (hourF >= 18.0f ? (hourF - 18.0f) : (hourF + 6.0f)) / 12.0f;
    if (phase12 < 0.0f) phase12 = 0.0f;
    if (phase12 > 1.0f) phase12 = 1.0f;
    float deg = 195.0f + phase12 * 150.0f;
    float rad = deg * 0.0174532925f;
    int ox = cx + static_cast<int>(roundf(cosf(rad) * r));
    int oy = cy + static_cast<int>(roundf(sinf(rad) * r));

    // Soft halo + Sun or Crescent Moon
    c.fillCircle(ox, oy, 13, colOrbHalo);
    c.fillCircle(ox, oy, 8, colOrb);
    if (!isDay) {
        // Carve crescent shadow
        c.fillCircle(ox + 4, oy - 2, 7, TFT_BLACK);
    }

    // Crisp floating time nested inside the arc
    char hhmm[12], ampm[4];
    formatTime(st.now, cfg.use24h, hhmm, sizeof(hhmm), ampm, sizeof(ampm));

    c.setTextDatum(MC_DATUM);
    c.setFont(w >= 300 ? &fonts::DejaVu56 : &fonts::DejaVu40);
    c.setTextColor(colMain);
    c.drawString(hhmm, cx, cy - 52);

    // Date & AM/PM below the horizon line
    char botBuf[44];
    if (st.timeValid) {
        int wd = (st.now.tm_wday >= 0 && st.now.tm_wday < 7) ? st.now.tm_wday : 0;
        int mo = (st.now.tm_mon >= 0 && st.now.tm_mon < 12) ? st.now.tm_mon : 0;
        snprintf(botBuf, sizeof(botBuf), "%s %s %d  %s",
                 kDaysShort[wd], kMonthsShort[mo], st.now.tm_mday, ampm);
    } else {
        snprintf(botBuf, sizeof(botBuf), "ORBITAL HORIZON");
    }
    c.setFont(&fonts::Font2);
    c.setTextColor(colMuted);
    c.drawString(botBuf, cx, cy + 16);

    if (st.hasNextAlarm) {
        char almBuf[20];
        snprintf(almBuf, sizeof(almBuf), "ALM %02u:%02u", st.nextAlarmH, st.nextAlarmM);
        c.setTextColor(colAccent);
        c.drawString(almBuf, cx, cy - 16);
    }
}

void ClockFaceRenderer::drawWeatherIcon(LoftieDisplay &d, LGFX_Sprite &c,
                                        const LoftieSettings &cfg, int cx, int cy,
                                        int wmo, bool isDay) {
    uint16_t colSun   = cfg.redMode ? d.scaledColor(235, 30, 18) : d.scaledColor(255, 198, 66);
    uint16_t colMoon  = cfg.redMode ? d.scaledColor(200, 24, 16) : d.scaledColor(215, 226, 255);
    uint16_t colCloud = cfg.redMode ? d.scaledColor(150, 18, 12) : d.scaledColor(208, 218, 234);
    uint16_t colRain  = cfg.redMode ? d.scaledColor(185, 22, 14) : d.scaledColor(84, 188, 255);
    uint16_t colSnow  = cfg.redMode ? d.scaledColor(210, 26, 18) : d.scaledColor(225, 242, 255);
    uint16_t colBolt  = cfg.redMode ? d.scaledColor(255, 42, 24) : d.scaledColor(255, 228, 72);

    bool hasSun   = (wmo <= 2);
    bool hasCloud = (wmo >= 1 && wmo <= 99);
    bool hasRain  = (wmo >= 51 && wmo <= 67) || (wmo >= 80 && wmo <= 82) || (wmo >= 95);
    bool hasSnow  = (wmo >= 71 && wmo <= 77) || (wmo >= 85 && wmo <= 86);
    bool hasFog   = (wmo == 45 || wmo == 48);
    bool hasStorm = (wmo >= 95);

    // Sun or Moon behind/standalone
    if (hasSun) {
        int sx = hasCloud ? cx - 12 : cx;
        int sy = hasCloud ? cy - 10 : cy;
        if (isDay) {
            c.fillCircle(sx, sy, 14, colSun);
            for (int i = 0; i < 8; ++i) {
                float a = i * 0.785398f + (millis() / 3000.0f);
                int x1 = sx + static_cast<int>(roundf(cosf(a) * 18));
                int y1 = sy + static_cast<int>(roundf(sinf(a) * 18));
                int x2 = sx + static_cast<int>(roundf(cosf(a) * 23));
                int y2 = sy + static_cast<int>(roundf(sinf(a) * 23));
                c.drawLine(x1, y1, x2, y2, colSun);
            }
        } else {
            c.fillCircle(sx, sy, 14, colMoon);
            c.fillCircle(sx + 6, sy - 4, 12, TFT_BLACK);
        }
    }

    // Layered cloud
    if (hasCloud && !hasFog) {
        int dy = (hasRain || hasSnow || hasStorm) ? -4 : 4;
        c.fillCircle(cx - 12, cy + dy + 4, 11, colCloud);
        c.fillCircle(cx + 2,  cy + dy - 2, 14, colCloud);
        c.fillCircle(cx + 16, cy + dy + 5, 10, colCloud);
        c.fillRoundRect(cx - 22, cy + dy + 4, 46, 12, 5, colCloud);
    }

    // Fog bands
    if (hasFog) {
        for (int i = -1; i <= 1; ++i) {
            c.fillRoundRect(cx - 22 + (i * 4), cy + i * 9, 44, 4, 2, colCloud);
        }
    }

    // Animated raindrops
    if (hasRain) {
        int phase = (millis() / 180) % 6;
        for (int i = -1; i <= 1; ++i) {
            int rx = cx + i * 11;
            int ry = cy + 16 + ((phase + (i + 1) * 2) % 6);
            c.drawLine(rx, ry, rx - 3, ry + 7, colRain);
            c.drawLine(rx + 1, ry, rx - 2, ry + 7, colRain);
        }
    }

    // Animated snowflakes
    if (hasSnow) {
        int phase = (millis() / 260) % 6;
        for (int i = -1; i <= 1; ++i) {
            int sx = cx + i * 12;
            int sy = cy + 16 + ((phase + (i + 1) * 2) % 6);
            c.fillCircle(sx, sy, 2, colSnow);
        }
    }

    // Lightning bolt
    if (hasStorm) {
        c.fillTriangle(cx + 2, cy + 10, cx - 5, cy + 21, cx + 1, cy + 21, colBolt);
        c.fillTriangle(cx - 1, cy + 19, cx + 5, cy + 19, cx - 2, cy + 30, colBolt);
    }
}

void ClockFaceRenderer::drawLiveWeather(LoftieDisplay &d, LGFX_Sprite &c,
                                        const LoftieSettings &cfg, const ClockRenderState &st) {
    int w = c.width();
    int h = c.height();
    bool landscape = (w >= h);
    uint32_t ms = millis();

    const WeatherData *wx = st.weather;
    bool hasWx  = (wx && wx->valid);
    int  wmo    = hasWx ? wx->wmoCode : 0;
    bool isDay  = hasWx ? wx->isDay   : true;

    bool hasSun   = (wmo <= 2);
    bool hasCloud = (wmo >= 1 && wmo <= 99);
    bool hasRain  = (wmo >= 51 && wmo <= 67) || (wmo >= 80 && wmo <= 82) || (wmo >= 95);
    bool hasSnow  = (wmo >= 71 && wmo <= 77) || (wmo >= 85 && wmo <= 86);
    bool hasFog   = (wmo == 45 || wmo == 48);
    bool hasStorm = (wmo >= 95);

    // 1) Pure black background (with subtle flash only during thunderstorm lightning)
    bool flashNow = hasStorm && ((ms % 4700) < 90);
    if (flashNow && !cfg.redMode) {
        c.fillSprite(d.scaledColor(24, 28, 40));
    } else {
        c.fillSprite(TFT_BLACK);
    }

    // 2) Full-screen celestial backdrop (Sun + rotating rays OR Moon + twinkling stars)
    if (hasSun) {
        int sx = w - 44;
        int sy = 40;
        if (isDay) {
            uint16_t sunHalo = cfg.redMode ? d.scaledColor(80, 10, 6)  : d.scaledColor(150, 128, 66);
            uint16_t sunCore = cfg.redMode ? d.scaledColor(210, 26, 16) : d.scaledColor(255, 214, 92);
            uint16_t rayCol  = cfg.redMode ? d.scaledColor(110, 14, 8) : d.scaledColor(210, 180, 96);
            c.fillCircle(sx, sy, 34, sunHalo);
            c.fillCircle(sx, sy, 20, sunCore);
            float baseA = ms / 4500.0f;
            for (int i = 0; i < 10; ++i) {
                float a = baseA + i * 0.628318f;
                int x1 = sx + static_cast<int>(roundf(cosf(a) * 26));
                int y1 = sy + static_cast<int>(roundf(sinf(a) * 26));
                int x2 = sx + static_cast<int>(roundf(cosf(a) * 44));
                int y2 = sy + static_cast<int>(roundf(sinf(a) * 44));
                c.drawLine(x1, y1, x2, y2, rayCol);
            }
        } else {
            // Twinkling night starfield across entire sky
            static const uint8_t kStars[][2] = {
                {8,12},{18,26},{29,10},{42,22},{55,14},{67,28},{79,16},
                {12,48},{24,62},{38,44},{62,54},{88,46},{15,80},{72,78},{90,68}
            };
            uint32_t ph = ms / 750;
            for (size_t i = 0; i < sizeof(kStars) / sizeof(kStars[0]); ++i) {
                int px = (kStars[i][0] * w) / 100;
                int py = (kStars[i][1] * h) / 100;
                bool tw = ((ph + i * 3) % 5) == 0;
                uint8_t br = tw ? 230 : 105;
                uint16_t sc = cfg.redMode ? d.scaledColor(br, 14, 10) : d.scaledColor(br, br, 255);
                if (tw) c.fillCircle(px, py, 1, sc);
                else    c.drawPixel(px, py, sc);
            }
            // Glowing crescent moon
            uint16_t moonHalo = cfg.redMode ? d.scaledColor(65, 8, 6)    : d.scaledColor(62, 74, 118);
            uint16_t moonCore = cfg.redMode ? d.scaledColor(210, 24, 16) : d.scaledColor(232, 240, 255);
            c.fillCircle(sx, sy, 26, moonHalo);
            c.fillCircle(sx, sy, 16, moonCore);
            c.fillCircle(sx + 7, sy - 4, 14, TFT_BLACK);
        }
    }

    // 3) Drifting layered atmospheric clouds across top & mid sky
    if (hasCloud && !hasFog) {
        uint16_t clDark  = cfg.redMode ? d.scaledColor(52, 7, 5)   : (isDay ? d.scaledColor(112, 134, 160) : d.scaledColor(42, 52, 78));
        uint16_t clLight = cfg.redMode ? d.scaledColor(76, 10, 8)  : (isDay ? d.scaledColor(156, 174, 196) : d.scaledColor(64, 76, 106));
        int drift1 = (ms / 90) % (w + 140) - 70;
        int drift2 = ((ms / 140) + w / 2) % (w + 160) - 80;
        auto drawCloud = [&](int cx, int cy, int s, uint16_t col) {
            c.fillCircle(cx - s, cy + 4, s * 7 / 10, col);
            c.fillCircle(cx, cy - 3, s, col);
            c.fillCircle(cx + s, cy + 5, s * 6 / 10, col);
            c.fillRoundRect(cx - s - 12, cy + 3, s * 2 + 24, s * 6 / 10 + 6, 8, col);
        };
        drawCloud(drift1, 34, 24, clDark);
        drawCloud(drift2, 62, 20, clLight);
        if (wmo >= 3) {
            int drift3 = ((ms / 110) + w / 3) % (w + 180) - 90;
            drawCloud(drift3, h - 30, 28, clDark);
        }
    }

    // 4) Rolling fog mist bands
    if (hasFog) {
        uint16_t fogCol = cfg.redMode ? d.scaledColor(68, 10, 8) : d.scaledColor(115, 124, 136);
        for (int i = 0; i < 5; ++i) {
            int fx = ((ms / (65 + i * 15)) + i * 73) % (w + 160) - 140;
            int fy = 26 + i * (h / 5);
            c.fillRoundRect(fx, fy, 140, 12, 6, fogCol);
        }
    }

    // 5) Full-screen parallax animated rain streaks
    if (hasRain) {
        uint16_t rCol1 = cfg.redMode ? d.scaledColor(155, 18, 12) : d.scaledColor(120, 200, 255);
        uint16_t rCol2 = cfg.redMode ? d.scaledColor(95, 12, 8)   : d.scaledColor(76, 136, 195);
        for (int i = 0; i < 26; ++i) {
            bool fast = (i % 2 == 0);
            int speed = fast ? 14 : 24;
            int rx = (i * 37 + (ms / (speed * 2))) % (w + 30) - 10;
            int ry = ((ms / speed) + i * 43) % (h + 24) - 20;
            int len = fast ? 14 : 9;
            c.drawLine(rx, ry, rx - 4, ry + len, fast ? rCol1 : rCol2);
        }
    }

    // 6) Full-screen gently swaying snowflakes
    if (hasSnow) {
        uint16_t sCol = cfg.redMode ? d.scaledColor(180, 20, 14) : d.scaledColor(230, 244, 255);
        for (int i = 0; i < 28; ++i) {
            int sy = ((ms / (28 + (i % 3) * 10)) + i * 31) % h;
            int sway = static_cast<int>(sinf(ms / 700.0f + i) * 7.0f);
            int sx = ((i * 29) % w + sway + w) % w;
            c.fillCircle(sx, sy, (i % 3 == 0) ? 2 : 1, sCol);
        }
    }

    // 7) Lightning bolt during storm flash
    if (flashNow) {
        uint16_t bolt = cfg.redMode ? d.scaledColor(255, 50, 30) : d.scaledColor(255, 248, 160);
        int bx = w * 3 / 4;
        c.fillTriangle(bx, 18, bx - 14, 62, bx - 2, 62, bolt);
        c.fillTriangle(bx - 6, 56, bx + 6, 56, bx - 12, 108, bolt);
    }

    // 8) Crisp floating typography over the live sky (with subtle drop-shadow for contrast)
    uint16_t colMain   = cfg.redMode ? d.scaledColor(250, 26, 16) : d.scaledColor(255, 253, 248);
    uint16_t colAccent = cfg.redMode ? d.scaledColor(200, 22, 14) : d.scaledColor(255, 232, 168);
    uint16_t colShadow = TFT_BLACK;

    char hhmm[12], ampm[4];
    formatTime(st.now, cfg.use24h, hhmm, sizeof(hhmm), ampm, sizeof(ampm));

    int timeY = h / 2 - 22;
    c.setTextDatum(MC_DATUM);
    c.setFont(landscape ? &fonts::DejaVu72 : &fonts::DejaVu56);
    c.setTextColor(colShadow);
    c.drawString(hhmm, w / 2 + 2, timeY + 2);
    c.setTextColor(colMain);
    c.drawString(hhmm, w / 2, timeY);

    // Floating live weather & date directly underneath (no bottom card!)
    c.setFont(&fonts::Font2);
    if (hasWx) {
        float tNow = cfg.useCelsius ? wx->tempC : (wx->tempC * 1.8f + 32.0f);
        float tHi  = cfg.useCelsius ? wx->highC : (wx->highC * 1.8f + 32.0f);
        float tLo  = cfg.useCelsius ? wx->lowC  : (wx->lowC  * 1.8f + 32.0f);
        const char *u = cfg.useCelsius ? "C" : "F";

        char line1[48];
        snprintf(line1, sizeof(line1), "%.0f%s  %s", tNow, u, WeatherData::conditionText(wx->wmoCode));
        c.setFont(&fonts::DejaVu24);
        c.setTextColor(colShadow);
        c.drawString(line1, w / 2 + 1, h / 2 + 34);
        c.setTextColor(colAccent);
        c.drawString(line1, w / 2, h / 2 + 33);

        char line2[52];
        if (wx->city[0]) {
            snprintf(line2, sizeof(line2), "%s  -  H:%.0f%s L:%.0f%s", wx->city, tHi, u, tLo, u);
        } else {
            snprintf(line2, sizeof(line2), "H:%.0f%s  L:%.0f%s", tHi, u, tLo, u);
        }
        c.setFont(&fonts::Font2);
        c.setTextColor(colShadow);
        c.drawString(line2, w / 2 + 1, h / 2 + 64);
        c.setTextColor(colMain);
        c.drawString(line2, w / 2, h / 2 + 63);
    } else {
        c.setTextColor(colAccent);
        c.drawString(st.wifiConnected ? "Fetching live weather..." : "Connect Wi-Fi for Weather",
                     w / 2, h / 2 + 38);
    }

    // Subtle top-left date + alarm indicator
    if (st.timeValid) {
        int wd = (st.now.tm_wday >= 0 && st.now.tm_wday < 7) ? st.now.tm_wday : 0;
        int mo = (st.now.tm_mon >= 0 && st.now.tm_mon < 12) ? st.now.tm_mon : 0;
        char dBuf[28];
        snprintf(dBuf, sizeof(dBuf), "%s %s %d %s", kDaysShort[wd], kMonthsShort[mo], st.now.tm_mday, ampm);
        c.setTextDatum(TL_DATUM);
        c.setFont(&fonts::Font2);
        c.setTextColor(colShadow);
        c.drawString(dBuf, 13, 13);
        c.setTextColor(colMain);
        c.drawString(dBuf, 12, 12);
    }
}

void ClockFaceRenderer::drawAnalogChrono(LoftieDisplay &d, LGFX_Sprite &c,
                                         const LoftieSettings &cfg, const ClockRenderState &st) {
    int w = c.width();
    int h = c.height();
    bool landscape = (w >= h);

    int cx = landscape ? (h / 2 + 8) : (w / 2);
    int cy = landscape ? (h / 2)     : (w / 2 + 6);
    int r  = (landscape ? (h / 2) : (w / 2)) - 14;

    uint16_t colBezel  = cfg.redMode ? d.scaledColor(90, 12, 8)   : d.scaledColor(64, 68, 78);
    uint16_t colTick   = cfg.redMode ? d.scaledColor(110, 14, 10) : d.scaledColor(120, 126, 138);
    uint16_t colHourMk = cfg.redMode ? d.scaledColor(220, 24, 16) : d.scaledColor(242, 240, 234);
    uint16_t colHand   = cfg.redMode ? d.scaledColor(245, 28, 18) : d.scaledColor(252, 250, 246);
    uint16_t colSec    = cfg.redMode ? d.scaledColor(175, 16, 10) : d.scaledColor(238, 62, 46); // Swiss railway red
    uint16_t colBox    = cfg.redMode ? d.scaledColor(36, 6, 4)    : d.scaledColor(24, 28, 36);
    uint16_t colMuted  = cfg.redMode ? d.scaledColor(105, 12, 8)  : d.scaledColor(136, 142, 156);

    // Outer bezel ring
    c.drawCircle(cx, cy, r + 2, colBezel);
    c.drawCircle(cx, cy, r + 1, colBezel);

    // 60 precision tick marks
    for (int i = 0; i < 60; ++i) {
        float ang = (i * 6.0f - 90.0f) * 0.0174532925f;
        bool isHour = (i % 5) == 0;
        int len = isHour ? 11 : 5;
        int x1 = cx + static_cast<int>(roundf(cosf(ang) * (r - len)));
        int y1 = cy + static_cast<int>(roundf(sinf(ang) * (r - len)));
        int x2 = cx + static_cast<int>(roundf(cosf(ang) * (r - 2)));
        int y2 = cy + static_cast<int>(roundf(sinf(ang) * (r - 2)));
        c.drawLine(x1, y1, x2, y2, isHour ? colHourMk : colTick);
        if (isHour) {
            c.drawLine(x1 + 1, y1, x2 + 1, y2, colHourMk);
            c.drawLine(x1, y1 + 1, x2, y2 + 1, colHourMk);
        }
    }

    // Mechanical date window at 3 o'clock
    if (st.timeValid) {
        char dayNum[8];
        snprintf(dayNum, sizeof(dayNum), "%d", st.now.tm_mday);
        int wx = cx + (r * 44) / 100;
        int wy = cy - 9;
        c.fillRoundRect(wx - 12, wy, 26, 18, 3, colBox);
        c.drawRoundRect(wx - 12, wy, 26, 18, 3, colBezel);
        c.setTextDatum(MC_DATUM);
        c.setFont(&fonts::Font2);
        c.setTextColor(colHourMk);
        c.drawString(dayNum, wx + 1, cy);
    }

    // Hand angles
    float secF  = st.timeValid ? static_cast<float>(st.now.tm_sec) : static_cast<float>((millis() / 1000) % 60);
    float minF  = (st.timeValid ? st.now.tm_min : 10) + secF / 60.0f;
    float hourF = (st.timeValid ? (st.now.tm_hour % 12) : 10) + minF / 60.0f;

    auto drawTaperedHand = [&](float deg, int len, int tail, float halfW, uint16_t color) {
        float a = (deg - 90.0f) * 0.0174532925f;
        float px = -sinf(a) * halfW;
        float py =  cosf(a) * halfW;
        int tipX = cx + static_cast<int>(roundf(cosf(a) * len));
        int tipY = cy + static_cast<int>(roundf(sinf(a) * len));
        int bX   = cx - static_cast<int>(roundf(cosf(a) * tail));
        int bY   = cy - static_cast<int>(roundf(sinf(a) * tail));
        c.fillTriangle(bX + (int)px, bY + (int)py, bX - (int)px, bY - (int)py, tipX, tipY, color);
    };

    // Hour & Minute hands
    drawTaperedHand(hourF * 30.0f, (r * 52) / 100, 12, 3.6f, colHand);
    drawTaperedHand(minF  * 6.0f,  (r * 76) / 100, 16, 2.5f, colHand);

    // Iconic Swiss-railway red lollipop second hand
    float sa = (secF * 6.0f - 90.0f) * 0.0174532925f;
    int sx1 = cx - static_cast<int>(roundf(cosf(sa) * 18));
    int sy1 = cy - static_cast<int>(roundf(sinf(sa) * 18));
    int sx2 = cx + static_cast<int>(roundf(cosf(sa) * (r - 16)));
    int sy2 = cy + static_cast<int>(roundf(sinf(sa) * (r - 16)));
    c.drawLine(sx1, sy1, sx2, sy2, colSec);
    c.fillCircle(sx2, sy2, 4, colSec);

    // Center jewel cap
    c.fillCircle(cx, cy, 5, colSec);
    c.fillCircle(cx, cy, 2, TFT_BLACK);

    // Side/bottom digital readout + weekday + alarm
    char hhmm[12], ampm[4];
    formatTime(st.now, cfg.use24h, hhmm, sizeof(hhmm), ampm, sizeof(ampm));

    if (landscape) {
        int rx = cx + r + 14;
        int rw = w - rx - 8;
        int rcx = rx + rw / 2;
        c.setTextDatum(MC_DATUM);
        c.setFont(&fonts::Font2);
        if (st.timeValid) {
            int wd = (st.now.tm_wday >= 0 && st.now.tm_wday < 7) ? st.now.tm_wday : 0;
            int mo = (st.now.tm_mon >= 0 && st.now.tm_mon < 12) ? st.now.tm_mon : 0;
            c.setTextColor(colMuted);
            c.drawString(kDaysShort[wd], rcx, cy - 36);
            char mBuf[16];
            snprintf(mBuf, sizeof(mBuf), "%s %d", kMonthsShort[mo], st.now.tm_mday);
            c.setTextColor(colHourMk);
            c.drawString(mBuf, rcx, cy - 16);
        }
        if (ampm[0]) {
            c.setTextColor(colSec);
            c.drawString(ampm, rcx, cy + 12);
        }
        if (st.hasNextAlarm) {
            char aBuf[16];
            snprintf(aBuf, sizeof(aBuf), "ALM %02u:%02u", st.nextAlarmH, st.nextAlarmM);
            c.setTextColor(colMuted);
            c.drawString(aBuf, rcx, cy + 38);
        }
    } else {
        int by = cy + r + 26;
        c.setTextDatum(MC_DATUM);
        c.setFont(&fonts::Font2);
        c.setTextColor(colMuted);
        char bBuf[32];
        snprintf(bBuf, sizeof(bBuf), "%s %s", hhmm, ampm);
        c.drawString(bBuf, w / 2, by);
    }
}

void ClockFaceRenderer::drawAlarmBanner(LoftieDisplay &d, LGFX_Sprite &c,
                                        const LoftieSettings &cfg, const ClockRenderState &st) {
    int w = c.width();
    bool pulse = ((millis() / 500) % 2) == 0;
    uint16_t bg = pulse ? d.scaledColor(220, 70, 20) : d.scaledColor(120, 32, 12);
    uint16_t fg = d.scaledColor(255, 250, 240);

    c.fillRoundRect(16, 10, w - 32, 34, 8, bg);
    c.setTextDatum(MC_DATUM);
    c.setFont(&fonts::Font2);
    c.setTextColor(fg);
    char buf[48];
    snprintf(buf, sizeof(buf), "ALARM: %s  (Snooze / Dismiss)", st.alarmLabel);
    c.drawString(buf, w / 2, 27);
}

void ClockFaceRenderer::drawSnoozeBadge(LoftieDisplay &d, LGFX_Sprite &c,
                                        const LoftieSettings &cfg, const ClockRenderState &st) {
    int w = c.width();
    uint16_t bg = cfg.redMode ? d.scaledColor(52, 8, 6)    : d.scaledColor(42, 30, 14);
    uint16_t bd = cfg.redMode ? d.scaledColor(150, 18, 12) : d.scaledColor(245, 166, 66);
    uint16_t fg = cfg.redMode ? d.scaledColor(235, 30, 18) : d.scaledColor(255, 214, 130);

    uint16_t remM = st.snoozeRemSec / 60;
    uint16_t remS = st.snoozeRemSec % 60;
    char buf[44];
    if (cfg.use24h) {
        snprintf(buf, sizeof(buf), "ZZZ %u:%02u  ->  %02u:%02u", remM, remS, st.snoozeWakeH, st.snoozeWakeM);
    } else {
        uint8_t h12 = st.snoozeWakeH % 12;
        if (h12 == 0) h12 = 12;
        snprintf(buf, sizeof(buf), "ZZZ %u:%02u  ->  %u:%02u%s",
                 remM, remS, h12, st.snoozeWakeM, st.snoozeWakeH >= 12 ? "p" : "a");
    }

    c.setFont(&fonts::Font2);
    int pw = c.textWidth(buf) + 24;
    if (pw > w - 16) pw = w - 16;
    int px = (w - pw) / 2;
    c.fillRoundRect(px, 8, pw, 24, 12, bg);
    c.drawRoundRect(px, 8, pw, 24, 12, bd);
    c.setTextDatum(MC_DATUM);
    c.setTextColor(fg);
    c.drawString(buf, w / 2, 20);
}

void ClockFaceRenderer::drawToast(LoftieDisplay &d, LGFX_Sprite &c,
                                  const LoftieSettings &cfg, const char *text) {
    int w = c.width();
    int h = c.height();
    c.setFont(&fonts::Font2);
    int tw = c.textWidth(text) + 24;
    if (tw > w - 16) tw = w - 16;
    int x = (w - tw) / 2;
    int y = h - 34;

    uint16_t bg = cfg.redMode ? d.scaledColor(45, 8, 6) : d.scaledColor(32, 36, 44);
    uint16_t fg = cfg.redMode ? d.scaledColor(240, 36, 24) : d.scaledColor(245, 245, 250);
    c.fillRoundRect(x, y, tw, 24, 12, bg);
    c.setTextDatum(MC_DATUM);
    c.setTextColor(fg);
    c.drawString(text, w / 2, y + 12);
}
