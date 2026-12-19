#include "display.h"
#include "board_pins.h"
#include <Arduino.h>

LoftieDisplay::LoftieDisplay() {
    // SPI2 (HSPI) @ 20 MHz, Mode 2 (matches stock disp_spi_add_device_with_speed)
    {
        auto cfg = _bus.config();
        cfg.spi_host   = HSPI_HOST;
        cfg.spi_mode   = 2;
        cfg.freq_write = 20000000;
        cfg.freq_read  = 16000000;
        cfg.spi_3wire  = false;
        cfg.use_lock   = true;
        cfg.dma_channel = 1;
        cfg.pin_sclk   = LoftiePins::TFT_SCLK;
        cfg.pin_mosi   = LoftiePins::TFT_MOSI;
        cfg.pin_miso   = -1;
        cfg.pin_dc     = LoftiePins::TFT_DC;
        _bus.config(cfg);
        _panel.setBus(&_bus);
    }

    // ST7789 240x320
    {
        auto cfg = _panel.config();
        cfg.pin_cs           = LoftiePins::TFT_CS;
        cfg.pin_rst          = LoftiePins::TFT_RST;
        cfg.pin_busy         = -1;
        cfg.memory_width     = 240;
        cfg.memory_height    = 320;
        cfg.panel_width      = 240;
        cfg.panel_height     = 320;
        cfg.offset_x         = 0;
        cfg.offset_y         = 0;
        cfg.offset_rotation  = 0;
        cfg.readable         = false;
        cfg.invert           = true;  // ST7789 panels are typically IPS/inverted
        cfg.rgb_order        = false;
        cfg.dlen_16bit       = false;
        cfg.bus_shared       = false;
        _panel.config(cfg);
    }

    setPanel(&_panel);
}

bool LoftieDisplay::begin() {
    pinMode(LoftiePins::TFT_BL, OUTPUT);
    digitalWrite(LoftiePins::TFT_BL, LOW);

    bool ok = init();
    // Stock uses PORTRAIT_INVERTED (MADCTL 0x36 = 0x00) -> landscape/portrait can be adjusted
    // on live bring-up once we see orientation on the physical clock.
    setRotation(1); // Landscape (320x240) for wide alarm clock face
    fillScreen(TFT_BLACK);
    setBrightnessPercent(80);
    return ok;
}

void LoftieDisplay::pulseBacklight(uint8_t pulses) {
    // U400 (1-wire pulse-counting LED boost IC, AW9364/SGM31323 style):
    // Pull LOW > 3 ms to shut down & reset internal counter to step 1 (max brightness),
    // then send `pulses` HIGH/LOW transitions (1 = max, 16 = min), ending HIGH.
    digitalWrite(LoftiePins::TFT_BL, LOW);
    delay(4); // > 3 ms guarantees reset/shutdown

    if (pulses == 0) {
        return; // Keep LOW = true blackout
    }

    noInterrupts();
    // First rising edge wakes driver at step 1 (max brightness)
    digitalWrite(LoftiePins::TFT_BL, HIGH);
    delayMicroseconds(30);
    for (uint8_t i = 1; i < pulses; ++i) {
        digitalWrite(LoftiePins::TFT_BL, LOW);
        delayMicroseconds(3);
        digitalWrite(LoftiePins::TFT_BL, HIGH);
        delayMicroseconds(3);
    }
    interrupts();
}

void LoftieDisplay::setHardwareBacklight(uint8_t level) {
    if (level > 16) level = 16;
    if (level == _hwLevel) return;
    _hwLevel = level;

    if (level == 0) {
        pulseBacklight(0);
    } else {
        // level 16 (brightest) -> 1 pulse; level 1 (dimmest) -> 16 pulses
        uint8_t pulses = 17 - level;
        pulseBacklight(pulses);
    }
}

void LoftieDisplay::setBrightnessPercent(uint8_t pct) {
    if (pct > 100) pct = 100;
    _pct = pct;

    if (pct == 0) {
        _rgbScale = 0.0f;
        setHardwareBacklight(0);
    } else if (pct <= 20) {
        // Ultra-dark zone: hold hardware at dimmest step (1 / 16 pulses)
        // and smoothly scale RGB pixel brightness from 6% up to 100%
        setHardwareBacklight(1);
        _rgbScale = 0.06f + 0.94f * (static_cast<float>(pct - 1) / 19.0f);
    } else {
        // Normal zone: full RGB, map 21..100 -> HW steps 1..16
        _rgbScale = 1.0f;
        uint8_t hw = 1 + static_cast<uint8_t>(((pct - 21) * 15) / 79);
        setHardwareBacklight(hw);
    }
}

uint16_t LoftieDisplay::scaledColor(uint8_t r, uint8_t g, uint8_t b) const {
    uint8_t sr = static_cast<uint8_t>(r * _rgbScale);
    uint8_t sg = static_cast<uint8_t>(g * _rgbScale);
    uint8_t sb = static_cast<uint8_t>(b * _rgbScale);
    return color565(sr, sg, sb);
}
