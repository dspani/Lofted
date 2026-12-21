#include "audio_engine.h"
#include "board_pins.h"
#include "npca110b_blobs.h"
#include <Arduino.h>
#include <Wire.h>
#include <driver/i2s.h>
#include <soc/io_mux_reg.h>
#include <soc/soc.h>
#include <math.h>

static constexpr uint32_t SAMPLE_RATE = 48000;
static constexpr float    TWO_PI_F    = 6.28318530718f;

const char *LoftieAudio::toneName(uint8_t id) {
    switch (id) {
        case TONE_MORNING_BELL:  return "Morning Bell";
        case TONE_GENTLE_CHORD:  return "Gentle Chord";
        case TONE_CLASSIC_CHIME: return "Classic Chime";
        default:                 return "Morning Bell";
    }
}

bool LoftieAudio::writeNpcaTriplet(uint8_t reg, uint8_t b0, uint8_t b1) {
    Wire.beginTransmission(LoftiePins::I2C_ADDR_NPCA110B);
    Wire.write(reg);
    Wire.write(b0);
    Wire.write(b1);
    return Wire.endTransmission(true) == 0;
}

bool LoftieAudio::writeNpcaBlob(const uint8_t *blob, size_t len) {
    size_t count = len / 3;
    for (size_t i = 0; i < count; ++i) {
        uint8_t reg = pgm_read_byte(&blob[i * 3 + 0]);
        uint8_t b0  = pgm_read_byte(&blob[i * 3 + 1]);
        uint8_t b1  = pgm_read_byte(&blob[i * 3 + 2]);
        if (!writeNpcaTriplet(reg, b0, b1)) {
            return false;
        }
        if ((i & 0x3F) == 0) yield();
    }
    return true;
}

bool LoftieAudio::initI2S() {
    i2s_config_t cfg = {};
    cfg.mode                 = static_cast<i2s_mode_t>(I2S_MODE_MASTER | I2S_MODE_TX);
    cfg.sample_rate          = SAMPLE_RATE;
    cfg.bits_per_sample      = I2S_BITS_PER_SAMPLE_32BIT; // 64*Fs BCLK for NPCA110B
    cfg.channel_format       = I2S_CHANNEL_FMT_RIGHT_LEFT;
    cfg.communication_format = I2S_COMM_FORMAT_STAND_I2S;
    cfg.intr_alloc_flags     = ESP_INTR_FLAG_LEVEL1;
    cfg.dma_buf_count        = 8;
    cfg.dma_buf_len          = 512;
    cfg.use_apll             = true;
    cfg.tx_desc_auto_clear   = true;
    cfg.fixed_mclk           = 0;
    cfg.mclk_multiple        = I2S_MCLK_MULTIPLE_256; // Exact 12.288 MHz MCLK in IDF 4.4

    if (i2s_driver_install(I2S_NUM_0, &cfg, 0, nullptr) != ESP_OK) {
        Serial.println("[AUDIO] i2s_driver_install failed");
        return false;
    }

    i2s_pin_config_t pins = {};
    pins.mck_io_num   = LoftiePins::I2S_MCLK; // GPIO 0
    pins.bck_io_num   = LoftiePins::I2S_BCLK; // GPIO 25
    pins.ws_io_num    = LoftiePins::I2S_WS;   // GPIO 32
    pins.data_out_num = LoftiePins::I2S_DOUT; // GPIO 12
    pins.data_in_num  = I2S_PIN_NO_CHANGE;

    if (i2s_set_pin(I2S_NUM_0, &pins) != ESP_OK) {
        Serial.println("[AUDIO] i2s_set_pin failed");
        return false;
    }

    i2s_zero_dma_buffer(I2S_NUM_0);
    return true;
}

bool LoftieAudio::initNPCA110B() {
    Wire.beginTransmission(LoftiePins::I2C_ADDR_NPCA110B);
    if (Wire.endTransmission(true) != 0) {
        Serial.println("[AUDIO] NPCA110B (0x73) not detected on I2C");
        return false;
    }

    Serial.println("[AUDIO] Uploading NPCA110B MaxxAudio DSP config (5.2 KB)...");
    bool ok = writeNpcaBlob(NPCA110B_BLOB_0, sizeof(NPCA110B_BLOB_0));
    delay(50);
    ok = ok && writeNpcaBlob(NPCA110B_BLOB_1, sizeof(NPCA110B_BLOB_1));
    delay(50);
    ok = ok && writeNpcaBlob(NPCA110B_BLOB_2, sizeof(NPCA110B_BLOB_2));
    ok = ok && writeNpcaBlob(NPCA110B_BLOB_3, sizeof(NPCA110B_BLOB_3));

    if (ok) {
        _codecReady = true;
        applyCodecVolume(_volPct);
        Serial.println("[AUDIO] NPCA110B init OK!");
    } else {
        Serial.println("[AUDIO] NPCA110B init FAILED during I2C upload");
    }
    return ok;
}

void LoftieAudio::applyCodecVolume(uint8_t pct) {
    if (!_codecReady) return;
    // Match stock NPCA110B_VOL_TABLE's concave logarithmic response (fast rise at low %, gentle taper at top):
    // 0% -> 0x00 (mute), 1% -> ~0x29 (stock L1), 40% -> ~0x3A, 100% -> 0x44 (clean max on stock speaker)
    uint8_t regVal = 0x00;
    if (pct > 0) {
        if (pct > 100) pct = 100;
        float t = static_cast<float>(pct) / 100.0f;
        float curve = logf(1.0f + 9.0f * t) / logf(10.0f); // 0.0 .. 1.0 logarithmic
        regVal = static_cast<uint8_t>(roundf(static_cast<float>(0x28) + curve * static_cast<float>(0x44 - 0x28)));
    }

    // Write L/R volume to 0xAD87 and strobe 0xAD86 (0 -> 1 -> 0) to latch into NPCA110B
    writeNpcaTriplet(0xFF, 0xAD, 0x87);
    writeNpcaTriplet(0x00, regVal, regVal);
    writeNpcaTriplet(0xFF, 0xAD, 0x86);
    writeNpcaTriplet(0x00, 0x00, 0x00);
    writeNpcaTriplet(0xFF, 0xAD, 0x86);
    writeNpcaTriplet(0x00, 0x00, 0x01);
    writeNpcaTriplet(0xFF, 0xAD, 0x86);
    writeNpcaTriplet(0x00, 0x00, 0x00);
}

bool LoftieAudio::begin(LoftieIOExpander *io) {
    _io = io;
    if (_io) _io->setAmpEnable(false); // Always muted until audio starts

    _i2sReady = initI2S();
    if (!_i2sReady) return false;

    // Give MCLK time to stabilize before uploading DSP config
    delay(100);
    _codecReady = initNPCA110B();

    xTaskCreatePinnedToCore(
        audioTaskTrampoline,
        "loftie_audio",
        4096,
        this,
        5, // High priority so Wi-Fi never starves I2S DMA
        nullptr,
        0
    );
    return _codecReady;
}

void LoftieAudio::setVolumePercent(uint8_t pct) {
    if (pct > 100) pct = 100;
    _volPct = pct;
    applyCodecVolume(pct);
}

void LoftieAudio::playTestChime(uint8_t toneId) {
    _toneId      = toneId % TONE_COUNT;
    _looping     = false;
    _playStartMs = millis();
    _playing     = true;
}

void LoftieAudio::startAlarm(uint8_t toneId) {
    _toneId      = toneId % TONE_COUNT;
    _looping     = true;
    _playStartMs = millis();
    _playing     = true;
}

void LoftieAudio::stop() {
    _playing = false;
    _looping = false;
    _wantAmp = false;
    if (_io && _ampState) {
        _io->setAmpEnable(false);
        _ampState = false;
    }
}

void LoftieAudio::setStreamSource(StreamSourceFn fn, void *ctx) {
    _streamCtx = ctx;
    _streamFn  = fn;
}

void LoftieAudio::loop() {
    bool want = _wantAmp;
    if (want != _ampState) {
        if (!_io || _io->setAmpEnable(want)) {
            _ampState = want;
        }
    }
}

void LoftieAudio::audioTaskTrampoline(void *arg) {
    static_cast<LoftieAudio *>(arg)->audioTaskLoop();
}

void LoftieAudio::audioTaskLoop() {
    static int16_t buf[512 * 2]; // 512 stereo 16-bit frames (~10.67 ms), expanded to 32-bit by i2s_write_expand
    static float   sinLut[513];
    for (int i = 0; i <= 512; ++i) {
        sinLut[i] = sinf(TWO_PI_F * static_cast<float>(i) / 512.0f);
    }
    // Linearly interpolated sine lookup (-96 dB purity, zero quantization whine)
    auto pureSin = [&](float phase01) -> float {
        float scaled = fmodf(phase01, 1.0f) * 512.0f;
        if (scaled < 0.0f) scaled += 512.0f;
        int idx = static_cast<int>(scaled);
        float frac = scaled - static_cast<float>(idx);
        return sinLut[idx] + (sinLut[idx + 1] - sinLut[idx]) * frac;
    };

    bool active = false;
    uint32_t sampleIdx = 0;
    uint32_t idleSinceMs = 0;

    // Pentatonic Morning Bell notes (Hz): C5, E5, G5, B5, D6, G5
    static const float kBellNotes[] = { 523.25f, 659.25f, 783.99f, 987.77f, 1174.66f, 783.99f };
    // Gentle Chord notes (Fmaj7 -> Cmaj7)
    static const float kChord1[] = { 349.23f, 440.00f, 523.25f, 659.25f };
    static const float kChord2[] = { 261.63f, 329.63f, 392.00f, 493.88f };

    for (;;) {
        if (!_playing) {
            // Check external AirPlay / wireless speaker stream when no alarm is active
            StreamSourceFn sfn = _streamFn;
            if (sfn && sfn(buf, 512, _streamCtx)) {
                idleSinceMs = 0;
                if (!active) {
                    i2s_zero_dma_buffer(I2S_NUM_0);
                    _wantAmp = true;
                    active = true;
                }
                // Volume is handled cleanly in hardware by NPCA110B; keep 3 dB digital headroom so peaks never clip or brown out 5V
                if (_volPct == 0) {
                    memset(buf, 0, sizeof(buf));
                } else {
                    for (int i = 0; i < 512 * 2; ++i) {
                        buf[i] = static_cast<int16_t>((static_cast<int32_t>(buf[i]) * 181) >> 8);
                    }
                }
                size_t written = 0;
                i2s_write_expand(I2S_NUM_0, buf, sizeof(buf), 16, 32, &written, portMAX_DELAY);
                continue;
            }

            if (active) {
                uint32_t now = millis();
                if (idleSinceMs == 0) {
                    idleSinceMs = now;
                }
                if (now - idleSinceMs < 650) {
                    // Feed silence briefly so transient Wi-Fi jitter doesn't toggle the amp (no pop)
                    memset(buf, 0, sizeof(buf));
                    size_t written = 0;
                    i2s_write_expand(I2S_NUM_0, buf, sizeof(buf), 16, 32, &written, portMAX_DELAY);
                    continue;
                }
                _wantAmp = false;
                i2s_zero_dma_buffer(I2S_NUM_0);
                active = false;
                idleSinceMs = 0;
            }
            sampleIdx = 0;
            vTaskDelay(pdMS_TO_TICKS(15));
            continue;
        }

        // Stop non-looping test chime after 3.2 seconds
        if (!_looping && (millis() - _playStartMs >= 3200)) {
            _playing = false;
            continue;
        }

        if (!active) {
            i2s_zero_dma_buffer(I2S_NUM_0);
            _wantAmp = true;
            active = true;
            sampleIdx = 0;
        }

        uint8_t tone = _toneId;
        // Hardware NPCA110B handles volume scaling; keep clean digital headroom (~0.78x) so alarms are clearly audible
        float volGain = (_volPct > 0) ? 0.78f : 0.0f;
        float alarmRamp = _looping ? fminf(1.0f, (millis() - _playStartMs) / 2500.0f) : 1.0f;
        float master = volGain * alarmRamp;

        // Wrap sampleIdx every 9.6s (exact LCM of 3.2s and 1.2s tone cycles) so float t never loses precision
        static constexpr uint32_t CYCLE_SAMPLES = (SAMPLE_RATE * 96u) / 10u;

        for (int i = 0; i < 512; ++i) {
            float t = static_cast<float>(sampleIdx) / static_cast<float>(SAMPLE_RATE);
            float s = 0.0f;

            if (tone == TONE_MORNING_BELL) {
                float cyc = fmodf(t, 3.2f);
                int idx = static_cast<int>(cyc / 0.50f);
                if (idx < 6) {
                    float nt = cyc - idx * 0.50f;
                    float f = kBellNotes[idx];
                    float atk = (nt < 0.008f) ? (nt / 0.008f) : 1.0f;
                    float dec = 1.0f / (1.0f + nt * 5.0f + nt * nt * 14.0f);
                    s = (0.80f * pureSin(f * nt) +
                         0.20f * pureSin(f * 2.0f * nt) * dec) * atk * dec;
                }
            } else if (tone == TONE_GENTLE_CHORD) {
                float cyc = fmodf(t, 3.2f);
                bool second = (cyc >= 1.6f);
                float nt = second ? (cyc - 1.6f) : cyc;
                const float *ch = second ? kChord2 : kChord1;
                float atk = (nt < 0.04f) ? (nt / 0.04f) : 1.0f;
                float dec = 1.0f / (1.0f + nt * 2.2f);
                for (int n = 0; n < 4; ++n) {
                    s += 0.25f * pureSin(ch[n] * nt);
                }
                s *= atk * dec;
            } else {
                float cyc = fmodf(t, 1.2f);
                if (cyc < 0.16f || (cyc >= 0.24f && cyc < 0.40f)) {
                    float nt = (cyc < 0.16f) ? cyc : (cyc - 0.24f);
                    float atk = (nt < 0.008f) ? (nt / 0.008f) : 1.0f;
                    float dec = 1.0f / (1.0f + nt * 9.0f);
                    s = (0.65f * pureSin(880.0f * nt) +
                         0.35f * pureSin(1318.51f * nt)) * atk * dec;
                }
            }

            int16_t pcm16 = static_cast<int16_t>(constrain(s * master * 28000.0f, -32767.0f, 32767.0f));
            buf[i * 2 + 0] = pcm16;
            buf[i * 2 + 1] = pcm16;
            if (++sampleIdx >= CYCLE_SAMPLES) sampleIdx = 0;
        }

        size_t written = 0;
        i2s_write_expand(I2S_NUM_0, buf, sizeof(buf), 16, 32, &written, portMAX_DELAY);
    }
}
