#pragma once
#include <stdint.h>

class WarmNightlight {
public:
    void begin();

    // Smooth perceptual brightness 0.0 .. 100.0 (with optional fade duration in ms)
    void setPercent(float pct, uint32_t fadeMs = 0);
    float getPercent() const { return _currentPct; }
    float getTargetPercent() const { return _targetPct; }

    // Call in loop() to advance smooth fades
    void update();

    // Convenience step up/down
    void adjust(float deltaPct, uint32_t fadeMs = 120);

private:
    static constexpr uint8_t  LEDC_CH       = 0;
    static constexpr uint32_t LEDC_FREQ_HZ  = 19500; // Ultrasonic (>19 kHz) so PWM never whines in speaker
    static constexpr uint8_t  LEDC_RES_BITS = 11;    // 0..2047 smooth steps
    static constexpr uint32_t MAX_DUTY      = (1u << LEDC_RES_BITS) - 1u;

    float    _currentPct = 0.0f;
    float    _startPct   = 0.0f;
    float    _targetPct  = 0.0f;
    uint32_t _fadeStart  = 0;
    uint32_t _fadeDur    = 0;

    void applyDuty(float pct);
};
