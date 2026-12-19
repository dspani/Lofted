#include "io_expander.h"
#include "board_pins.h"
#include <Arduino.h>
#include <Wire.h>

// PCA9555 registers
static constexpr uint8_t REG_INPUT_0  = 0x00;
static constexpr uint8_t REG_OUTPUT_0 = 0x02;
static constexpr uint8_t REG_OUTPUT_1 = 0x03;
static constexpr uint8_t REG_CONFIG_0 = 0x06;
static constexpr uint8_t REG_CONFIG_1 = 0x07;

bool LoftieIOExpander::begin() {
    // Match stock BTN_init GPIO setup
    pinMode(13, OUTPUT);
    digitalWrite(13, HIGH);
    pinMode(21, OUTPUT);
    digitalWrite(21, HIGH);

    // Pre-set output latches BEFORE switching pins to outputs so HT8691R amp stays muted
    // P1.7=1, P1.5=0 (reset), P1.3=0 (HT8691R speaker amp MUTED!)
    _out0 = 0x04; // P0.7=0 (reset), P0.2=1 (SD power)
    _out1 = 0x80; // P1.7=1, P1.5=0, P1.3=0 (amp muted)
    bool ok = writeReg(REG_OUTPUT_0, _out0);
    ok = ok && writeReg(REG_OUTPUT_1, _out1);

    // Match stock BTN_init direction regs: Port 0 = 0x7B (outputs: bit 2, 7), Port 1 = 0x57 (outputs: bit 3, 5, 7)
    ok = ok && writeReg(REG_CONFIG_0, 0x7B);
    ok = ok && writeReg(REG_CONFIG_1, 0x57);

    // Release resets matching stock BTN_init sequence
    delay(20);
    _out1 |= 0x20; // P1.5 = 1 (release audio/peripheral reset)
    ok = ok && writeReg(REG_OUTPUT_1, _out1);
    delay(150);

    _out0 |= 0x80; // P0.7 = 1 (release peripheral reset)
    ok = ok && writeReg(REG_OUTPUT_0, _out0);
    delay(20);

    return ok;
}

bool LoftieIOExpander::writeReg(uint8_t reg, uint8_t val) {
    Wire.beginTransmission(LoftiePins::I2C_ADDR_PCA9555);
    Wire.write(reg);
    Wire.write(val);
    return Wire.endTransmission() == 0;
}

bool LoftieIOExpander::readRegs(uint8_t startReg, uint8_t *buf, uint8_t len) {
    Wire.beginTransmission(LoftiePins::I2C_ADDR_PCA9555);
    Wire.write(startReg);
    if (Wire.endTransmission(true) != 0) return false;
    uint8_t got = Wire.requestFrom(LoftiePins::I2C_ADDR_PCA9555, len);
    if (got != len) return false;
    for (uint8_t i = 0; i < len; ++i) buf[i] = Wire.read();
    return true;
}

bool LoftieIOExpander::readPorts(uint8_t &port0, uint8_t &port1) {
    uint8_t buf[2] = {0, 0};
    if (!readRegs(REG_INPUT_0, buf, 2)) return false;
    port0 = buf[0];
    port1 = buf[1];
    return true;
}

uint8_t LoftieIOExpander::readButtonsPressed() {
    uint8_t p0 = 0xFF, p1 = 0xFF;
    if (!readPorts(p0, p1)) return 0;
    // Active-low on bits 3..6 -> invert and shift down to bits 0..3
    return static_cast<uint8_t>((~p0 & 0x78) >> 3);
}

bool LoftieIOExpander::setSdPower(bool enable) {
    if (enable) _out0 |= 0x04;
    else        _out0 &= ~0x04;
    return writeReg(REG_OUTPUT_0, _out0);
}

bool LoftieIOExpander::setAmpEnable(bool enable) {
    if (enable) _out1 |= 0x08;
    else        _out1 &= ~0x08;
    return writeReg(REG_OUTPUT_1, _out1);
}
