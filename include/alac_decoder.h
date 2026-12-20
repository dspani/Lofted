#pragma once
#include <stddef.h>
#include <stdint.h>

// Lightweight 16-bit stereo Apple Lossless (ALAC) decoder for AirPlay 1 (RAOP).
// Based on David Hammerton's MIT-licensed ALAC decoder (used in shairport).
struct AlacConfig {
    uint32_t frameLength        = 352;
    uint8_t  compatibleVersion  = 0;
    uint8_t  sampleSize         = 16;
    uint8_t  riceHistoryMult    = 40;
    uint8_t  riceInitialHistory = 10;
    uint8_t  riceKModifier      = 14;
    uint8_t  channels           = 2;
    uint16_t maxRun             = 255;
    uint32_t maxFrameBytes      = 0;
    uint32_t avgBitRate         = 0;
    uint32_t sampleRate         = 44100;
};

class AlacDecoder {
public:
    AlacDecoder() = default;
    ~AlacDecoder();

    bool configure(const AlacConfig &cfg);
    // Decodes one ALAC packet into interleaved stereo 16-bit PCM (L, R, L, R...).
    // Returns number of stereo frames decoded (0 on error).
    size_t decodeFrame(const uint8_t *inBuf, size_t inLen, int16_t *outStereo, size_t maxFrames);

private:
    AlacConfig _cfg{};
    int32_t   *_predA  = nullptr;
    int32_t   *_predB  = nullptr;
    int32_t   *_outA   = nullptr;
    int32_t   *_outB   = nullptr;
    uint32_t   _bufCap = 0;

    // Bitstream reader state
    const uint8_t *_in    = nullptr;
    size_t         _inLen = 0;
    size_t         _bytePos = 0;
    int            _bitPos  = 0;

    uint32_t readBits(int n);
    uint32_t readBit();
    void     entropyDecode(int32_t *out, int numSamples, int readSampleSize,
                           int riceInitialHistory, int riceKModifier, int riceHistoryMult);
    void     unpredict(int32_t *errorBuf, int32_t *outBuf, int numSamples,
                       const int16_t *coefs, int numCoefs, int quant, int sampleSize);
    void     freeBuffers();
};
