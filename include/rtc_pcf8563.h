#pragma once
#include <stdint.h>

struct RtcDateTime {
    uint16_t year;
    uint8_t  month;
    uint8_t  day;
    uint8_t  hour;
    uint8_t  minute;
    uint8_t  second;
    bool     oscStopped; // VL/OSF flag (true = time needs NTP sync)
};

class LoftieRTC {
public:
    bool begin();
    bool read(RtcDateTime &dt);
    bool write(const RtcDateTime &dt);

private:
    static uint8_t bcd2bin(uint8_t b) { return ((b >> 4) * 10) + (b & 0x0F); }
    static uint8_t bin2bcd(uint8_t v) { return static_cast<uint8_t>(((v / 10) << 4) | (v % 10)); }
};
