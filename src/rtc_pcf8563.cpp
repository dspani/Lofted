#include "rtc_pcf8563.h"
#include "board_pins.h"
#include <Wire.h>

bool LoftieRTC::begin() {
    Wire.beginTransmission(LoftiePins::I2C_ADDR_PCF8563);
    return Wire.endTransmission() == 0;
}

bool LoftieRTC::read(RtcDateTime &dt) {
    Wire.beginTransmission(LoftiePins::I2C_ADDR_PCF8563);
    Wire.write(0x02); // VL_seconds register
    if (Wire.endTransmission(true) != 0) return false;
    if (Wire.requestFrom(LoftiePins::I2C_ADDR_PCF8563, static_cast<uint8_t>(7)) != 7) return false;

    uint8_t sec  = Wire.read();
    uint8_t min  = Wire.read();
    uint8_t hour = Wire.read();
    uint8_t day  = Wire.read();
    (void)Wire.read(); // weekday
    uint8_t mon  = Wire.read();
    uint8_t yr   = Wire.read();

    dt.oscStopped = (sec & 0x80) != 0;
    dt.second     = bcd2bin(sec & 0x7F);
    dt.minute     = bcd2bin(min & 0x7F);
    dt.hour       = bcd2bin(hour & 0x3F);
    dt.day        = bcd2bin(day & 0x3F);
    dt.month      = bcd2bin(mon & 0x1F);
    dt.year       = 2000 + bcd2bin(yr);
    return true;
}

bool LoftieRTC::write(const RtcDateTime &dt) {
    Wire.beginTransmission(LoftiePins::I2C_ADDR_PCF8563);
    Wire.write(0x02);
    Wire.write(bin2bcd(dt.second) & 0x7F); // clears VL/OSF flag
    Wire.write(bin2bcd(dt.minute));
    Wire.write(bin2bcd(dt.hour));
    Wire.write(bin2bcd(dt.day));
    Wire.write(0); // weekday
    Wire.write(bin2bcd(dt.month));
    Wire.write(bin2bcd(static_cast<uint8_t>(dt.year >= 2000 ? dt.year - 2000 : dt.year)));
    return Wire.endTransmission() == 0;
}
