#pragma once
#include <stdint.h>

class LoftieIOExpander {
public:
    bool begin();

    // Read raw 16-bit input state (Port 0 = low byte, Port 1 = high byte)
    bool readPorts(uint8_t &port0, uint8_t &port1);

    // Button bitmask from Port 0 bits 3..6 (active-high after inversion: 1 = pressed)
    // Bit 0 -> P0.3, Bit 1 -> P0.4, Bit 2 -> P0.5, Bit 3 -> P0.6
    uint8_t readButtonsPressed();

    // Control SD card power/reset line (Port 0 bit 2)
    bool setSdPower(bool enable);

    // Control HT8691R Class-D speaker amp enable (Port 1 bit 3: false = muted/silent, true = unmuted)
    bool setAmpEnable(bool enable);

private:
    uint8_t _out0 = 0x84; // P0.7=1, P0.2=1
    uint8_t _out1 = 0xA0; // P1.7=1, P1.5=1, P1.3=0 (speaker amp muted!)

    bool writeReg(uint8_t reg, uint8_t val);
    bool readRegs(uint8_t startReg, uint8_t *buf, uint8_t len);
};
