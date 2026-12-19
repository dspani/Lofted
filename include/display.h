#pragma once
#include <LovyanGFX.hpp>
#include <stdint.h>

class LoftieDisplay : public lgfx::LGFX_Device {
public:
    LoftieDisplay();

    // Initialize ST7789 + GPIO 33 1-wire pulse backlight driver
    bool begin();

    // Hardware backlight level:
    //   0      = hardware off (true blackout, GPIO 33 held low > 3ms)
    //   1..16  = U400 1-wire brightness steps (1 = dimmest HW, 16 = brightest HW)
    void setHardwareBacklight(uint8_t level);
    uint8_t getHardwareBacklight() const { return _hwLevel; }

    // Unified brightness percentage (0..100):
    //   0        = true blackout
    //   1..20    = ultra-dark mode (HW step 1 + software RGB scaling 8%..100%)
    //   21..100  = HW steps 1..16 at full RGB
    void setBrightnessPercent(uint8_t pct);
    uint8_t getBrightnessPercent() const { return _pct; }

    // Software RGB scale factor (0.0 .. 1.0) for ultra-dark night dimming
    float getRgbScale() const { return _rgbScale; }

    // Helper: scale an 8-bit RGB color by current ultra-dark RGB factor
    uint16_t scaledColor(uint8_t r, uint8_t g, uint8_t b) const;

private:
    lgfx::Panel_ST7789 _panel;
    lgfx::Bus_SPI      _bus;
    uint8_t _hwLevel = 0;
    uint8_t _pct = 80;
    float   _rgbScale = 1.0f;

    void pulseBacklight(uint8_t pulses);
};
