#pragma once
#include "io_expander.h"
#include <stddef.h>
#include <stdint.h>

enum AlarmToneId : uint8_t {
    TONE_MORNING_BELL = 0,
    TONE_GENTLE_CHORD = 1,
    TONE_CLASSIC_CHIME = 2,
    TONE_COUNT = 3
};

class LoftieAudio {
public:
    bool begin(LoftieIOExpander *io);
    void loop(); // Handles thread-safe I2C amp mute/unmute on Core 1

    // Volume: 0..100% (maps to NPCA110B hardware steps 0..12 + smooth PCM gain)
    void setVolumePercent(uint8_t pct);
    uint8_t getVolumePercent() const { return _volPct; }

    // Play a short ~3s preview chime (auto-mutes amp when done)
    void playTestChime(uint8_t toneId);

    // Start continuous looping alarm audio (gentle fade-in)
    void startAlarm(uint8_t toneId);

    // Stop playback immediately and mute HT8691R speaker amp
    void stop();

    // Optional external 48 kHz stereo PCM stream (e.g. AirPlay 1).
    // Alarms and test chimes automatically take priority over the stream.
    using StreamSourceFn = bool (*)(int16_t *outStereo48k, size_t frames, void *ctx);
    void setStreamSource(StreamSourceFn fn, void *ctx);

    bool isPlaying() const { return _playing; }
    bool isCodecReady() const { return _codecReady; }

    static const char *toneName(uint8_t id);

private:
    LoftieIOExpander *_io         = nullptr;
    StreamSourceFn    _streamFn   = nullptr;
    void             *_streamCtx  = nullptr;
    bool              _codecReady = false;
    bool              _i2sReady   = false;
    volatile bool     _playing    = false;
    volatile bool     _looping    = false;
    volatile bool     _wantAmp    = false;
    bool              _ampState   = false;
    volatile uint8_t  _toneId     = TONE_MORNING_BELL;
    volatile uint8_t  _volPct     = 65;
    volatile uint32_t _playStartMs = 0;

    bool initI2S();
    bool initNPCA110B();
    bool writeNpcaBlob(const uint8_t *blob, size_t len);
    bool writeNpcaTriplet(uint8_t reg, uint8_t b0, uint8_t b1);
    void applyCodecVolume(uint8_t pct);

    static void audioTaskTrampoline(void *arg);
    void audioTaskLoop();
};
