#pragma once
#include <stdint.h>

namespace LoftiePins {

// System I2C0 (100 kHz)
constexpr int I2C_SDA = 26;
constexpr int I2C_SCL = 27;
constexpr uint32_t I2C_FREQ_HZ = 100000;

// I2C 7-bit Device Addresses
constexpr uint8_t I2C_ADDR_PCA9555  = 0x20; // 16-bit GPIO expander (buttons + SD reset)
constexpr uint8_t I2C_ADDR_PCF8563  = 0x51; // External battery-backed RTC
constexpr uint8_t I2C_ADDR_NPCA110B = 0x73; // Nuvoton MaxxAudio DSP / I2S DAC

// Front Display: ST7789 (240x320) on SPI2 (HSPI), Mode 2, 20 MHz
constexpr int TFT_MOSI = 18;
constexpr int TFT_SCLK = 2;
constexpr int TFT_CS   = 5;
constexpr int TFT_DC   = 23;
constexpr int TFT_RST  = 4;
constexpr int TFT_BL   = 33; // 1-wire pulse-counting LED boost IC (U400)

// Warm Nightlight LED Array (Loftie_P6 D102-D109)
constexpr int NIGHTLIGHT_PWM = 19; // LEDC Channel 0

// Audio I2S0 -> NPCA110B -> HT8691R
constexpr int I2S_MCLK = 0;
constexpr int I2S_BCLK = 25;
constexpr int I2S_WS   = 32;
constexpr int I2S_DOUT = 12;

// Internal SD Card (SPI3 / VSPI, LittleFS)
constexpr int SD_MOSI = 22;
constexpr int SD_MISO = 34;
constexpr int SD_SCLK = 14;
constexpr int SD_CS   = 15;

// Analog Sensors (ADC1, 12-bit, 6dB atten)
// Note: Bring-up firmware verifies which channel is Ambient Light vs Battery
constexpr int ADC_SENSOR_0 = 36; // ADC1_CH0 (SENSOR_VP)
constexpr int ADC_SENSOR_1 = 39; // ADC1_CH3 (SENSOR_VN)

} // namespace LoftiePins
