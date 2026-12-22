#include "nightlight.h"
#include "board_pins.h"
#include <Arduino.h>
#include <math.h>

void WarmNightlight::begin() {
    ledcSetup(LEDC_CH, LEDC_FREQ_HZ, LEDC_RES_BITS);
    ledcAttachPin(LoftiePins::NIGHTLIGHT_PWM, LEDC_CH);
    _currentPct = 0.0f;
    _targetPct  = 0.0f;
    applyDuty(0.0f);
}

void WarmNightlight::applyDuty(float pct) {
    if (pct <= 0.0f) {
        ledcWrite(LEDC_CH, 0);
        return;
    }
    if (pct > 100.0f) pct = 100.0f;

    // Gamma 2.4 perceptual curve so 1..20% gives a super-smooth ultra-low warm glow
    float norm = pct / 100.0f;
    uint32_t duty = static_cast<uint32_t>(roundf(powf(norm, 2.4f) * MAX_DUTY));
    if (duty == 0 && pct > 0.0f) duty = 1; // Ensure >0% always lights minimally
    ledcWrite(LEDC_CH, duty);
}

void WarmNightlight::setPercent(float pct, uint32_t fadeMs) {
    if (pct < 0.0f) pct = 0.0f;
    if (pct > 100.0f) pct = 100.0f;

    if (fabsf(_targetPct - pct) < 0.01f && (_fadeDur > 0 || fabsf(_currentPct - pct) < 0.01f)) {
        return;
    }

    _targetPct = pct;
    if (fadeMs == 0) {
        _currentPct = pct;
        _fadeDur = 0;
        applyDuty(pct);
    } else {
        _startPct  = _currentPct;
        _fadeStart = millis();
        _fadeDur   = fadeMs;
    }
}

void WarmNightlight::adjust(float deltaPct, uint32_t fadeMs) {
    setPercent(_targetPct + deltaPct, fadeMs);
}

void WarmNightlight::update() {
    if (_fadeDur == 0) return;
    uint32_t elapsed = millis() - _fadeStart;
    if (elapsed >= _fadeDur) {
        _currentPct = _targetPct;
        _fadeDur = 0;
        applyDuty(_currentPct);
    } else {
        float t = static_cast<float>(elapsed) / static_cast<float>(_fadeDur);
        _currentPct = _startPct + (_targetPct - _startPct) * t;
        applyDuty(_currentPct);
    }
}
