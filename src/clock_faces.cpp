#include "clock_faces.h"
#include <esp_heap_caps.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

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
    if (cfg.screenPct == 0 && !st.alarmActive) {
        return; // True hardware blackout (wakes automatically during an active alarm)
    }

    canvas.fillSprite(TFT_BLACK);

    if (st.speakerMode && st.airplay && st.airplay->connected) {
        drawSpeakerMode(disp, canvas, cfg, st);
    } else {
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
    }

    if (st.alarmActive) {
        drawAlarmBanner(disp, canvas, cfg, st);
    } else if (st.alarmSnoozed) {
        drawSnoozeBadge(disp, canvas, cfg, st);
    }
    if (st.toastLevelKind != 0) {
        drawLevelHud(disp, canvas, cfg, st.toastLevelKind, st.toastLevelPct);
    } else if (st.toastText && st.toastText[0] != '\0') {
        drawToast(disp, canvas, cfg, st.toastText);
    }

    canvas.pushSprite(0, 0);
}

static void formatAlarmShort(bool use24h, uint8_t h, uint8_t m, char *out, size_t n) {
    if (use24h) {
        snprintf(out, n, "%02u:%02u", h, m);
    } else {
        uint8_t h12 = h % 12;
        if (h12 == 0) h12 = 12;
        snprintf(out, n, "%u:%02u%s", h12, m, h >= 12 ? "p" : "a");
    }
}

// Sets text size to targetScale, shrinking proportionally only if text exceeds maxW
static void setFittedTextSize(LGFX_Sprite &c, const char *str, float targetScale, int maxW) {
    c.setTextSize(1.0f);
    int baseW = c.textWidth(str);
    float sc = targetScale;
    if (baseW > 0 && static_cast<int>(baseW * sc) > maxW) {
        sc = static_cast<float>(maxW) / static_cast<float>(baseW);
    }
    c.setTextSize(sc);
}

void ClockFaceRenderer::drawMinimalModern(LoftieDisplay &d, LGFX_Sprite &c,
                                          const LoftieSettings &cfg, const ClockRenderState &st) {
    int w = c.width();
    int h = c.height();

    uint16_t colMain   = cfg.redMode ? d.scaledColor(245, 24, 16) : d.scaledColor(250, 247, 240);
    uint16_t colAccent = cfg.redMode ? d.scaledColor(175, 18, 12) : d.scaledColor(255, 186, 102);
    uint16_t colMuted  = cfg.redMode ? d.scaledColor(95, 12, 8)   : d.scaledColor(118, 124, 138);
    uint16_t colPill   = cfg.redMode ? d.scaledColor(38, 6, 4)    : d.scaledColor(28, 30, 36);

    // Top status bar: next closest alarm pill (left; snooze badge takes top center when snoozed)
    c.setFont(&fonts::Font2);
    if (!st.alarmSnoozed && st.hasNextAlarm) {
        char tStr[12], almBuf[24];
        formatAlarmShort(cfg.use24h, st.nextAlarmH, st.nextAlarmM, tStr, sizeof(tStr));
        snprintf(almBuf, sizeof(almBuf), "ALM %s", tStr);
        int pw = c.textWidth(almBuf) + 16;
        c.fillRoundRect(12, 8, pw, 22, 11, colPill);
        c.setTextDatum(ML_DATUM);
        c.setTextColor(colAccent);
        c.drawString(almBuf, 20, 19);
    }

    if (!st.alarmSnoozed) {
        c.setTextDatum(MR_DATUM);
        c.setTextColor(colMuted);
        if (st.apMode) {
            c.drawString("AP: Lofted-Clock", w - 12, 19);
        } else if (st.nightlightPct >= 0.5f) {
            char nlBuf[20];
            snprintf(nlBuf, sizeof(nlBuf), "NL %.0f%%", st.nightlightPct);
            c.drawString(nlBuf, w - 12, 19);
        } else if (st.wifiConnected) {
            c.fillCircle(w - 16, 19, 3, colMuted);
        }
    }

    // Main time (extra-large bold geometric numerals, auto-fit to screen width)
    char hhmm[12], ampm[4];
    formatTime(st.now, cfg.use24h, hhmm, sizeof(hhmm), ampm, sizeof(ampm));

    c.setTextDatum(MC_DATUM);
    c.setFont(w >= 300 ? &fonts::DejaVu72 : &fonts::DejaVu56);
    setFittedTextSize(c, hhmm, w >= 300 ? 1.62f : 1.38f, w - 14);
    c.setTextColor(colMain);
    c.drawString(hhmm, w / 2, h / 2 - 2);
    c.setTextSize(1.0f);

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
    c.drawString(dateBuf, w / 2, h - 18);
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

    // Extra-large classic serif time, auto-fit to screen width
    c.setTextDatum(MC_DATUM);
    c.setFont(&fonts::FreeSerifBold24pt7b);
    setFittedTextSize(c, hhmm, w >= 300 ? 2.55f : 1.95f, w - 14);
    c.setTextColor(colMain);
    c.drawString(hhmm, w / 2, h / 2 - 12);
    c.setTextSize(1.0f);

    // Subtle hairline divider
    int ruleW = (w * 64) / 100;
    c.drawFastHLine((w - ruleW) / 2, h - 46, ruleW, colRule);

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
    c.drawString(dateBuf, w / 2, h - 22);

    // Subtle AM/PM + next closest alarm cue at top center (yields to snooze badge when snoozed)
    if (!st.alarmSnoozed) {
        c.setFont(&fonts::Font2);
        c.setTextColor(colGold);
        if (st.hasNextAlarm) {
            char tStr[12], topBuf[36];
            formatAlarmShort(cfg.use24h, st.nextAlarmH, st.nextAlarmM, tStr, sizeof(tStr));
            if (ampm[0]) {
                snprintf(topBuf, sizeof(topBuf), "%s  -  ALM %s", ampm, tStr);
            } else {
                snprintf(topBuf, sizeof(topBuf), "ALM %s", tStr);
            }
            c.drawString(topBuf, w / 2, 16);
        } else if (ampm[0]) {
            c.drawString(ampm, w / 2, 16);
        }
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

    // Next closest alarm at top center (yields to snooze badge when snoozed)
    if (!st.alarmSnoozed && st.hasNextAlarm) {
        char tStr[12], almBuf[24];
        formatAlarmShort(cfg.use24h, st.nextAlarmH, st.nextAlarmM, tStr, sizeof(tStr));
        snprintf(almBuf, sizeof(almBuf), "ALM %s", tStr);
        c.setTextDatum(MC_DATUM);
        c.setFont(&fonts::Font2);
        c.setTextColor(colSub);
        c.drawString(almBuf, w / 2, 16);
    }

    char hhmm[12], ampm[4];
    formatTime(st.now, cfg.use24h, hhmm, sizeof(hhmm), ampm, sizeof(ampm));

    c.setTextDatum(MC_DATUM);
    c.setFont(w >= 300 ? &fonts::Font8 : &fonts::Font7);
    setFittedTextSize(c, "88:88", w >= 300 ? 1.42f : 1.38f, w - 12);

    // Subtle ghosted "88:88" unlit tube segments
    c.setTextColor(colGhost);
    c.drawString("88:88", w / 2, h / 2 - 6);

    // Lit Nixie digits
    c.setTextColor(colGlow);
    c.drawString(hhmm, w / 2, h / 2 - 6);
    c.setTextSize(1.0f);

    // Seconds + AM/PM below digits
    char subBuf[32];
    if (st.timeValid) {
        snprintf(subBuf, sizeof(subBuf), ":%02d  %s", st.now.tm_sec, ampm);
    } else {
        snprintf(subBuf, sizeof(subBuf), "OFFLINE");
    }
    c.setFont(&fonts::Orbitron_Light_24);
    c.setTextColor(colSub);
    c.drawString(subBuf, w / 2, h - 22);
}

void ClockFaceRenderer::drawUltraDarkNight(LoftieDisplay &d, LGFX_Sprite &c,
                                           const LoftieSettings &cfg, const ClockRenderState &st) {
    int w = c.width();
    int h = c.height();

    // Intentionally ultra-minimal & low-luminance deep red (or dim warm amber if redMode off)
    uint16_t colNight = cfg.redMode
        ? d.scaledColor(165, 12, 8)
        : d.scaledColor(175, 42, 14);
    uint16_t colDim   = cfg.redMode
        ? d.scaledColor(110, 8, 6)
        : d.scaledColor(120, 28, 10);

    char hhmm[12], ampm[4];
    formatTime(st.now, cfg.use24h, hhmm, sizeof(hhmm), ampm, sizeof(ampm));

    c.setTextDatum(MC_DATUM);
    c.setFont(w >= 300 ? &fonts::DejaVu72 : &fonts::DejaVu56);
    setFittedTextSize(c, hhmm, w >= 300 ? 1.72f : 1.45f, w - 12);
    c.setTextColor(colNight);
    c.drawString(hhmm, w / 2, h / 2 - 6);
    c.setTextSize(1.0f);

    // Dim next closest (or snoozed) alarm time below
    if (st.alarmSnoozed || st.hasNextAlarm) {
        char tStr[12], almBuf[24];
        if (st.alarmSnoozed) {
            formatAlarmShort(cfg.use24h, st.snoozeWakeH, st.snoozeWakeM, tStr, sizeof(tStr));
            snprintf(almBuf, sizeof(almBuf), "ZZZ %s", tStr);
        } else {
            formatAlarmShort(cfg.use24h, st.nextAlarmH, st.nextAlarmM, tStr, sizeof(tStr));
            snprintf(almBuf, sizeof(almBuf), "ALM %s", tStr);
        }
        c.setFont(&fonts::Font2);
        c.setTextColor(colDim);
        c.drawString(almBuf, w / 2, h - 20);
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
    char buf[64];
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

void ClockFaceRenderer::drawLevelHud(LoftieDisplay &d, LGFX_Sprite &c,
                                     const LoftieSettings &cfg, uint8_t kind, uint8_t pct) {
    const int w = c.width();
    const int h = c.height();
    const int boxW = (w - 28 < 248) ? (w - 28) : 248;
    const int boxH = 58;
    const int x = (w - boxW) / 2;
    const int y = h - boxH - 14;

    const bool isLight = (kind == 2);
    uint16_t bg     = cfg.redMode ? d.scaledColor(34, 6, 4)    : d.scaledColor(22, 26, 34);
    uint16_t border = cfg.redMode ? d.scaledColor(120, 16, 10) : d.scaledColor(64, 72, 88);
    uint16_t colOff = cfg.redMode ? d.scaledColor(58, 10, 8)   : d.scaledColor(46, 52, 64);
    uint16_t colOn  = cfg.redMode
        ? d.scaledColor(245, 34, 22)
        : (isLight ? d.scaledColor(255, 186, 82) : d.scaledColor(246, 244, 238));
    uint16_t colTxt = cfg.redMode ? d.scaledColor(210, 28, 18) : d.scaledColor(196, 202, 214);

    // Outer HUD card
    c.fillRoundRect(x, y, boxW, boxH, 16, bg);
    c.drawRoundRect(x, y, boxW, boxH, 16, border);

    // Left icon + label
    const int icx = x + 30;
    const int icy = y + 21;
    if (isLight) {
        // Warm nightlight dome + base glow icon
        c.fillCircle(icx, icy - 1, 7, colOn);
        c.fillRect(icx - 7, icy - 1, 15, 7, bg);
        c.fillRoundRect(icx - 8, icy + 2, 16, 3, 1, colOn);
        c.drawFastHLine(icx - 5, icy + 7, 10, colOn);
    } else {
        // Screen brightness sun icon
        c.fillCircle(icx, icy, 5, colOn);
        for (int a = 0; a < 8; ++a) {
            float rad = a * 0.78539816f;
            int x1 = icx + static_cast<int>(roundf(cosf(rad) * 8.0f));
            int y1 = icy + static_cast<int>(roundf(sinf(rad) * 8.0f));
            int x2 = icx + static_cast<int>(roundf(cosf(rad) * 11.0f));
            int y2 = icy + static_cast<int>(roundf(sinf(rad) * 11.0f));
            c.drawLine(x1, y1, x2, y2, colOn);
        }
    }
    c.setFont(&fonts::Font2);
    c.setTextDatum(MC_DATUM);
    c.setTextColor(colTxt);
    c.drawString(isLight ? "LIGHT" : "SCREEN", icx, y + boxH - 13);

    // Round percentage to nearest fifth (0..5 bars); keep >0% at >=1 bar so low glow looks active
    int bars = 0;
    if (pct > 0) {
        bars = static_cast<int>((static_cast<int>(pct) + 10) / 20);
        if (bars < 1) bars = 1;
        if (bars > 5) bars = 5;
    }

    // 5-segment ascending bar chart on the right
    static const int kBarH[5] = { 12, 17, 22, 27, 32 };
    const int barW   = (boxW >= 230) ? 20 : 16;
    const int gap    = (boxW >= 230) ? 9  : 7;
    const int totalW = 5 * barW + 4 * gap;
    const int startX = x + boxW - 18 - totalW;
    const int baseY  = y + boxH - 13;

    for (int i = 0; i < 5; ++i) {
        int bx = startX + i * (barW + gap);
        int bh = kBarH[i];
        int by = baseY - bh;
        bool lit = (i < bars);
        c.fillRoundRect(bx, by, barW, bh, 4, lit ? colOn : colOff);
    }
}

static bool getPngDims(const uint8_t *buf, size_t len, uint16_t &w, uint16_t &h) {
    if (len < 24) return false;
    if (buf[0] != 0x89 || buf[1] != 'P' || buf[2] != 'N' || buf[3] != 'G') return false;
    uint32_t pw = (static_cast<uint32_t>(buf[16]) << 24) | (static_cast<uint32_t>(buf[17]) << 16) |
                  (static_cast<uint32_t>(buf[18]) << 8)  | buf[19];
    uint32_t ph = (static_cast<uint32_t>(buf[20]) << 24) | (static_cast<uint32_t>(buf[21]) << 16) |
                  (static_cast<uint32_t>(buf[22]) << 8)  | buf[23];
    if (pw == 0 || ph == 0 || pw > 4096 || ph > 4096) return false;
    w = static_cast<uint16_t>(pw);
    h = static_cast<uint16_t>(ph);
    return true;
}

static bool getJpegDims(const uint8_t *buf, size_t len, uint16_t &w, uint16_t &h) {
    if (len < 4 || buf[0] != 0xFF || buf[1] != 0xD8) return false;
    size_t i = 2;
    while (i + 9 < len) {
        if (buf[i] != 0xFF) { i++; continue; }
        while (i < len && buf[i] == 0xFF) i++;
        if (i >= len) break;
        uint8_t marker = buf[i++];
        if (marker == 0xD9 || marker == 0xDA) break;
        if (marker == 0x01 || (marker >= 0xD0 && marker <= 0xD7)) continue;
        if (i + 2 > len) break;
        uint16_t segLen = static_cast<uint16_t>((buf[i] << 8) | buf[i + 1]);
        if (segLen < 2 || i + segLen > len) break;
        if (marker == 0xC0 || marker == 0xC1 || marker == 0xC2 || marker == 0xC3) {
            if (i + 7 < len) {
                h = static_cast<uint16_t>((buf[i + 3] << 8) | buf[i + 4]);
                w = static_cast<uint16_t>((buf[i + 5] << 8) | buf[i + 6]);
                return (w > 0 && h > 0);
            }
            break;
        }
        i += segLen;
    }
    return false;
}

// Draws up to maxLines word-wrapped lines and returns the Y coordinate below the last line
static int drawWrappedText(LGFX_Sprite &c, const char *text, int x, int y,
                           int maxW, int lineH, int maxLines) {
    if (!text || !text[0]) return y;
    const char *p = text;
    int line = 0;
    while (*p && line < maxLines) {
        while (*p == ' ') p++;
        if (!*p) break;

        char buf[96];
        size_t len = 0;
        size_t lastSpace = 0;
        const char *q = p;

        while (*q && len + 1 < sizeof(buf)) {
            buf[len] = *q;
            buf[len + 1] = '\0';
            if (*q == ' ') lastSpace = len;
            if (c.textWidth(buf) > maxW) {
                if (lastSpace > 0 && line + 1 < maxLines) {
                    len = lastSpace;
                }
                break;
            }
            len++;
            q++;
        }

        if (len == 0) {
            buf[0] = *p++;
            buf[1] = '\0';
            len = 1;
        } else {
            buf[len] = '\0';
            p += len;
        }

        // Ellipsis on last line if more text remains
        if (line + 1 == maxLines && *p != '\0') {
            while (len > 1 && c.textWidth(buf) + c.textWidth("...") > maxW) {
                buf[--len] = '\0';
            }
            if (len + 3 < sizeof(buf)) {
                strcpy(buf + len, "...");
            }
        }

        c.drawString(buf, x, y + line * lineH);
        line++;
    }
    return y + line * lineH;
}

void ClockFaceRenderer::drawSpeakerMode(LoftieDisplay &d, LGFX_Sprite &c,
                                        const LoftieSettings &cfg, const ClockRenderState &st) {
    static constexpr int ART_SIZE = 152;
    const int w = c.width();
    const int h = c.height();
    const AirPlayState &ap = *st.airplay;

    uint16_t colTitle  = cfg.redMode ? d.scaledColor(245, 28, 18)  : d.scaledColor(250, 248, 244);
    uint16_t colArtist = cfg.redMode ? d.scaledColor(185, 20, 14)  : d.scaledColor(255, 186, 102);
    uint16_t colMuted  = cfg.redMode ? d.scaledColor(110, 14, 10)  : d.scaledColor(126, 134, 148);
    uint16_t colTrack  = cfg.redMode ? d.scaledColor(42, 8, 6)     : d.scaledColor(36, 40, 48);
    uint16_t colLive   = cfg.redMode ? d.scaledColor(220, 28, 18)  : d.scaledColor(84, 214, 134);
    uint16_t colFrame  = cfg.redMode ? d.scaledColor(70, 12, 8)    : d.scaledColor(48, 52, 62);

    // Lazy-init 152x152 PSRAM sprite for decoded album art
    if (!_artSpriteReady) {
        _artSprite.setColorDepth(16);
        _artSprite.setPsram(true);
        _artSpriteReady = _artSprite.createSprite(ART_SIZE, ART_SIZE);
    }

    // Re-decode album art only when artVersion changes
    if (_artSpriteReady && st.airplaySrc && ap.artVersion != _cachedArtVer) {
        _cachedArtVer = ap.artVersion;
        _artHasImage  = false;
        _artSprite.fillSprite(TFT_BLACK);

        if (ap.artLen > 0) {
            uint8_t *tmp = static_cast<uint8_t *>(
                heap_caps_malloc(ap.artLen, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)
            );
            if (tmp) {
                bool isPng = false;
                uint32_t ver = 0;
                size_t got = st.airplaySrc->copyAlbumArt(tmp, ap.artLen, isPng, ver);
                if (got > 0) {
                    uint16_t iw = 0, ih = 0;
                    bool gotDims = isPng ? getPngDims(tmp, got, iw, ih)
                                         : getJpegDims(tmp, got, iw, ih);
                    float sx = (gotDims && iw > 0) ? (static_cast<float>(ART_SIZE) / iw) : 0.25f;
                    float sy = (gotDims && ih > 0) ? (static_cast<float>(ART_SIZE) / ih) : 0.25f;
                    float sc = (sx < sy) ? sx : sy;
                    int ox = (gotDims && iw > 0) ? (ART_SIZE - static_cast<int>(iw * sc)) / 2 : 0;
                    int oy = (gotDims && ih > 0) ? (ART_SIZE - static_cast<int>(ih * sc)) / 2 : 0;

                    if (isPng) {
                        _artHasImage = _artSprite.drawPng(tmp, got, ox, oy, ART_SIZE, ART_SIZE, 0, 0, sc, sc);
                    } else {
                        _artHasImage = _artSprite.drawJpg(tmp, got, ox, oy, ART_SIZE, ART_SIZE, 0, 0, sc, sc);
                    }
                    Serial.printf("[AIRPLAY] Art decode %s: %ux%u (%u B, sc=%.3f)\n",
                                  _artHasImage ? "OK" : "FAIL", iw, ih, static_cast<unsigned>(got), sc);
                }
                free(tmp);
            }
        }
    }

    // --- Top bar: AIRPLAY status (left) + live clock time (right) ---
    c.setFont(&fonts::Font2);
    uint16_t dotCol = ap.playing ? colLive : colMuted;
    c.fillCircle(20, 18, 4, dotCol);
    c.setTextDatum(ML_DATUM);
    c.setTextColor(ap.playing ? colTitle : colMuted);
    c.drawString(ap.playing ? "AIRPLAY" : "AIRPLAY · PAUSED", 30, 18);

    char hhmm[12] = "--:--";
    char ampm[4]  = "";
    if (st.timeValid) {
        formatTime(st.now, cfg.use24h, hhmm, sizeof(hhmm), ampm, sizeof(ampm));
    }
    char timeStr[20];
    if (ampm[0]) snprintf(timeStr, sizeof(timeStr), "%s %s", hhmm, ampm);
    else         snprintf(timeStr, sizeof(timeStr), "%s", hhmm);
    c.setTextDatum(MR_DATUM);
    c.setTextColor(colTitle);
    c.drawString(timeStr, w - 14, 18);

    // --- Left: Album art (or sleek vinyl placeholder) ---
    const int artX = 14;
    const int artY = 38;
    if (_artSpriteReady && _artHasImage) {
        _artSprite.pushSprite(&c, artX, artY);
        c.drawRoundRect(artX - 1, artY - 1, ART_SIZE + 2, ART_SIZE + 2, 6, colFrame);
    } else {
        c.fillRoundRect(artX, artY, ART_SIZE, ART_SIZE, 10, colTrack);
        c.drawRoundRect(artX, artY, ART_SIZE, ART_SIZE, 10, colFrame);
        int cx = artX + ART_SIZE / 2;
        int cy = artY + ART_SIZE / 2;
        c.drawCircle(cx, cy, 52, colFrame);
        c.drawCircle(cx, cy, 38, colFrame);
        c.drawCircle(cx, cy, 24, colFrame);
        c.fillCircle(cx, cy, 14, colArtist);
        c.fillCircle(cx, cy, 4, TFT_BLACK);
    }

    // --- Right: Song title, Artist, Album ---
    const int textX = artX + ART_SIZE + 14;
    const int textW = w - textX - 12;
    int curY = artY + 12;

    c.setTextDatum(TL_DATUM);
    c.setFont(&fonts::Font2);
    c.setTextColor(colTitle);
    const char *songStr = ap.title[0] ? ap.title : "AirPlay Audio";
    curY = drawWrappedText(c, songStr, textX, curY, textW, 19, 3);

    curY += 8;
    c.setTextColor(colArtist);
    const char *artistStr = ap.artist[0] ? ap.artist : "Lofted Speaker";
    curY = drawWrappedText(c, artistStr, textX, curY, textW, 18, 2);

    if (ap.album[0] && curY < artY + ART_SIZE - 18) {
        curY += 6;
        c.setTextColor(colMuted);
        drawWrappedText(c, ap.album, textX, curY, textW, 16, 1);
    }

    // --- Bottom: Progress bar & Volume ---
    const int barX = 14;
    const int barY = h - 34;
    const int barW = w - 28;
    c.fillRoundRect(barX, barY, barW, 4, 2, colTrack);
    if (ap.progressDurSec > 0) {
        int fillW = static_cast<int>((static_cast<uint64_t>(ap.progressPosSec) * barW) / ap.progressDurSec);
        if (fillW > barW) fillW = barW;
        if (fillW > 0) {
            c.fillRoundRect(barX, barY, fillW, 4, 2, colArtist);
        }
        char posBuf[12], durBuf[12];
        snprintf(posBuf, sizeof(posBuf), "%u:%02u",
                 static_cast<unsigned>(ap.progressPosSec / 60),
                 static_cast<unsigned>(ap.progressPosSec % 60));
        snprintf(durBuf, sizeof(durBuf), "%u:%02u",
                 static_cast<unsigned>(ap.progressDurSec / 60),
                 static_cast<unsigned>(ap.progressDurSec % 60));
        c.setFont(&fonts::Font2);
        c.setTextColor(colMuted);
        c.setTextDatum(TL_DATUM);
        c.drawString(posBuf, barX, barY + 8);
        c.setTextDatum(TR_DATUM);
        c.drawString(durBuf, barX + barW, barY + 8);
    }

    char volBuf[16];
    snprintf(volBuf, sizeof(volBuf), "VOL %u%%", ap.volumePct);
    c.setFont(&fonts::Font2);
    c.setTextColor(colMuted);
    c.setTextDatum(TC_DATUM);
    c.drawString(volBuf, w / 2, barY + 8);
}
