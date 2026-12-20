#pragma once
#include <stddef.h>
#include <stdint.h>
#include <functional>

struct AirPlayState {
    bool     connected      = false;
    bool     playing        = false;
    uint8_t  volumePct      = 65;
    char     title[96]      = "";
    char     artist[96]     = "";
    char     album[96]      = "";
    uint32_t progressPosSec = 0;
    uint32_t progressDurSec = 0;
    uint32_t metaVersion    = 0;
    uint32_t artVersion     = 0;
    bool     artIsPng       = false;
    size_t   artLen         = 0;
};

class AirPlayReceiver {
public:
    using VolumeCallback = std::function<void(uint8_t pct)>;

    bool begin(const char *deviceName, VolumeCallback onVolume = nullptr);
    // Call once Wi-Fi connects (and MDNS.begin() has been called) to advertise _raop._tcp
    void announceMdns();
    // Call from Core 1 loop() to dispatch volume updates & pause timeouts safely
    void loop();

    // Thread-safe snapshot of current Now Playing state for the UI
    void getState(AirPlayState &out) const;

    // Thread-safe copy of raw JPEG/PNG album art into caller's buffer (or returns length)
    size_t copyAlbumArt(uint8_t *dst, size_t maxLen, bool &isPng, uint32_t &version) const;

    // Called from LoftieAudio Core 0 task: fills `outFrames` stereo 48 kHz frames.
    // Returns true if active audio was written, false if paused/idle.
    bool readStereo48k(int16_t *outStereo, size_t outFrames);

    bool isConnected() const { return _connected; }
    bool isStreaming() const { return _streaming; }

    // Immediately pause streaming & RTP work when an OTA firmware upload begins
    void pauseForOta();

private:
    char           _deviceName[32] = "Lofted";
    bool           _mdnsAdded      = false;
    bool           _started        = false;
    VolumeCallback _onVolume;

    volatile bool     _connected       = false;
    volatile bool     _streaming       = false;
    volatile bool     _otaPaused       = false;
    volatile uint32_t _lastAudioMs     = 0;
    volatile int16_t  _pendingVolPct   = -1;
    volatile uint8_t  _volumePct       = 65;

    // PSRAM ring buffer for 44.1 kHz 16-bit stereo frames (65536 frames = 256 KB, ~1.48 s)
    static constexpr uint32_t RING_FRAMES    = 65536;
    static constexpr uint32_t RING_MASK      = RING_FRAMES - 1;
    static constexpr uint32_t PREBUF_FRAMES  = 17640; // ~400 ms initial jitter buffer
    static constexpr uint32_t RECOVER_FRAMES = 6615;  // ~150 ms fast recovery if underrun occurs

    int16_t          *_ringBuf      = nullptr;
    volatile uint32_t _ringWrite    = 0;
    volatile uint32_t _ringRead     = 0;
    volatile bool     _prebuffering = true;
    volatile bool     _recovering   = false;
    uint32_t          _resampleFrac = 0; // 16.16 fixed-point phase

    // Metadata & album art (PSRAM, protected by mutex)
    AirPlayState      _state{};
    uint8_t          *_artBuf    = nullptr;
    static constexpr size_t ART_MAX_BYTES = 786432; // 768 KB max JPEG/PNG in 8 MB PSRAM

    // Crypto & codec state
    bool              _useAlac    = true;
    bool              _encrypted  = false;
    uint8_t           _aesKey[16]{};
    uint8_t           _aesIv[16]{};

    // RTP sequence tracking, FLUSH watermark & diagnostics
    bool              _haveSeq     = false;
    uint16_t          _lastSeq     = 0;
    volatile bool     _flushActive = false;
    volatile uint16_t _flushSeq    = 0;
    volatile uint32_t _statRx      = 0;
    volatile uint32_t _statDrop    = 0;
    volatile uint32_t _statOoo     = 0;
    volatile uint32_t _statUnder   = 0;

    void flushAudio();
    void pushPcm44k(const int16_t *stereo, size_t frames);
    void parseDmap(const uint8_t *buf, size_t len);
    void parseParameters(const char *body, size_t len);

    static void rtspTaskTrampoline(void *arg);
    static void rtpTaskTrampoline(void *arg);
    void rtspTaskLoop();
    void rtpTaskLoop();
};
