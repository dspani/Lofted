#include "alac_decoder.h"
#include <Arduino.h>
#include <esp_heap_caps.h>
#include <string.h>

AlacDecoder::~AlacDecoder() {
    freeBuffers();
}

void AlacDecoder::freeBuffers() {
    if (_predA) { free(_predA); _predA = nullptr; }
    if (_predB) { free(_predB); _predB = nullptr; }
    if (_outA)  { free(_outA);  _outA  = nullptr; }
    if (_outB)  { free(_outB);  _outB  = nullptr; }
    _bufCap = 0;
}

bool AlacDecoder::configure(const AlacConfig &cfg) {
    _cfg = cfg;
    if (_cfg.frameLength == 0 || _cfg.frameLength > 4096) {
        _cfg.frameLength = 352;
    }
    if (_bufCap < _cfg.frameLength) {
        freeBuffers();
        size_t bytes = _cfg.frameLength * sizeof(int32_t);
        // Keep hot ALAC decode arrays (~5.6 KB for 352-frame AirPlay) in fast internal SRAM
        uint32_t caps = (bytes <= 4096) ? (MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)
                                        : (MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        _predA = static_cast<int32_t *>(heap_caps_malloc(bytes, caps));
        _predB = static_cast<int32_t *>(heap_caps_malloc(bytes, caps));
        _outA  = static_cast<int32_t *>(heap_caps_malloc(bytes, caps));
        _outB  = static_cast<int32_t *>(heap_caps_malloc(bytes, caps));
        if (!_predA || !_predB || !_outA || !_outB) {
            freeBuffers();
            return false;
        }
        _bufCap = _cfg.frameLength;
    }
    return true;
}

inline uint32_t AlacDecoder::readBit() {
    if (_bytePos >= _inLen) return 0;
    uint32_t b = (_in[_bytePos] >> (7 - _bitPos)) & 1u;
    if (++_bitPos == 8) {
        _bitPos = 0;
        _bytePos++;
    }
    return b;
}

uint32_t AlacDecoder::readBits(int n) {
    uint32_t val = 0;
    while (n > 0) {
        if (_bytePos >= _inLen) return val << n;
        int avail = 8 - _bitPos;
        int take = (n < avail) ? n : avail;
        uint8_t mask = static_cast<uint8_t>((1u << take) - 1u);
        uint8_t bits = static_cast<uint8_t>((_in[_bytePos] >> (avail - take)) & mask);
        val = (val << take) | bits;
        _bitPos += take;
        if (_bitPos == 8) {
            _bitPos = 0;
            _bytePos++;
        }
        n -= take;
    }
    return val;
}

static inline int32_t signExtend(uint32_t val, int bits) {
    int shift = 32 - bits;
    return static_cast<int32_t>(val << shift) >> shift;
}

static inline int lg3a(uint32_t x) {
    if (x == 0) return -1;
    return 31 - __builtin_clz(x);
}

static inline int32_t signOf(int32_t x) {
    return (x > 0) ? 1 : ((x < 0) ? -1 : 0);
}

void AlacDecoder::entropyDecode(int32_t *out, int numSamples, int readSampleSize,
                                int riceInitialHistory, int riceKModifier, int riceHistoryMult) {
    int history = riceInitialHistory;
    int signModifier = 0;

    auto decodeUnsigned = [&](int k, int escapeBits) -> uint32_t {
        int x = 0;
        while (x < 9 && readBit() == 1) {
            x++;
        }
        if (x > 8) {
            return readBits(escapeBits);
        }
        if (k > 1) {
            uint32_t top = readBits(k - 1);
            uint32_t rem = (top == 0) ? 0 : (((top << 1) | readBit()) - 1);
            return static_cast<uint32_t>(x) * ((1u << k) - 1u) + rem;
        }
        return static_cast<uint32_t>(x);
    };

    for (int i = 0; i < numSamples; ++i) {
        int k = lg3a((history >> 9) + 3);
        if (k > riceKModifier) k = riceKModifier;

        uint32_t x = decodeUnsigned(k, readSampleSize);
        x += static_cast<uint32_t>(signModifier);
        signModifier = 0;

        int32_t val = (x & 1u)
            ? -static_cast<int32_t>((x + 1u) >> 1)
            : static_cast<int32_t>(x >> 1);
        out[i] = val;

        if (x > 0xFFFFu) {
            history = 0xFFFF;
        } else {
            history += static_cast<int>(x * riceHistoryMult) - ((history * riceHistoryMult) >> 9);
        }

        if ((history < 128) && (i + 1 < numSamples)) {
            int kRun = 7 - lg3a(static_cast<uint32_t>(history)) + ((history + 16) >> 6);
            if (kRun > riceKModifier) kRun = riceKModifier;
            if (kRun < 1) kRun = 1;
            uint32_t blockSize = decodeUnsigned(kRun, 16);
            if (blockSize > 0) {
                int toFill = static_cast<int>(blockSize);
                if (i + 1 + toFill > numSamples) {
                    toFill = numSamples - (i + 1);
                }
                memset(&out[i + 1], 0, static_cast<size_t>(toFill) * sizeof(int32_t));
                i += toFill;
            }
            if (blockSize <= 0xFFFFu) {
                signModifier = 1;
            }
            history = 0;
        }
    }
}

void AlacDecoder::unpredict(int32_t *errorBuf, int32_t *outBuf, int numSamples,
                            const int16_t *coefs, int numCoefs, int quant, int sampleSize) {
    if (numSamples <= 0) return;

    if (numCoefs == 0) {
        memcpy(outBuf, errorBuf, static_cast<size_t>(numSamples) * sizeof(int32_t));
        return;
    }

    outBuf[0] = errorBuf[0];

    if (numCoefs == 31) {
        for (int i = 1; i < numSamples; ++i) {
            outBuf[i] = signExtend(static_cast<uint32_t>(outBuf[i - 1] + errorBuf[i]), sampleSize);
        }
        return;
    }

    // Warm-up samples using 1st-order delta
    int warmup = (numCoefs < numSamples) ? numCoefs : (numSamples - 1);
    for (int i = 1; i <= warmup; ++i) {
        outBuf[i] = signExtend(static_cast<uint32_t>(errorBuf[i] + outBuf[i - 1]), sampleSize);
    }

    int16_t mutCoefs[32];
    memcpy(mutCoefs, coefs, static_cast<size_t>(numCoefs) * sizeof(int16_t));

    for (int i = numCoefs + 1; i < numSamples; ++i) {
        int32_t topOut = outBuf[i - numCoefs - 1];
        int32_t sum = 0;
        for (int j = 0; j < numCoefs; ++j) {
            sum += (outBuf[i - 1 - j] - topOut) * mutCoefs[j];
        }

        int32_t errVal = errorBuf[i];
        int32_t val = (quant > 0) ? (((1 << (quant - 1)) + sum) >> quant) : sum;
        val += errVal + topOut;
        outBuf[i] = signExtend(static_cast<uint32_t>(val), sampleSize);

        // Adaptive coefficient update
        if (errVal > 0) {
            for (int j = numCoefs - 1; j >= 0 && errVal > 0; --j) {
                int32_t diff = topOut - outBuf[i - 1 - j];
                int32_t s = signOf(diff);
                mutCoefs[j] -= static_cast<int16_t>(s);
                errVal -= ((diff * s) >> quant) * (numCoefs - j);
            }
        } else if (errVal < 0) {
            for (int j = numCoefs - 1; j >= 0 && errVal < 0; --j) {
                int32_t diff = topOut - outBuf[i - 1 - j];
                int32_t s = signOf(diff);
                mutCoefs[j] += static_cast<int16_t>(s);
                errVal -= ((diff * -s) >> quant) * (numCoefs - j);
            }
        }
    }
}

size_t AlacDecoder::decodeFrame(const uint8_t *inBuf, size_t inLen, int16_t *outStereo, size_t maxFrames) {
    if (!inBuf || inLen < 4 || !outStereo || !_predA) return 0;

    _in      = inBuf;
    _inLen   = inLen;
    _bytePos = 0;
    _bitPos  = 0;

    // 3-bit channel count: 0 = mono (SCE), 1 = stereo (CPE)
    uint32_t channels = readBits(3);
    if (channels > 1) return 0;

    readBits(4);  // element instance tag
    readBits(12); // unused header bits

    uint32_t hasSize         = readBit();
    uint32_t wastedBytes     = readBits(2);
    uint32_t isNotCompressed = readBit();

    uint32_t numSamples = _cfg.frameLength;
    if (hasSize) {
        numSamples = readBits(32);
    }
    if (numSamples == 0 || numSamples > _bufCap || numSamples > maxFrames) {
        return 0;
    }

    if (channels == 0) {
        // Mono frame -> duplicate to stereo
        if (!isNotCompressed) {
            readBits(8); // interlacingShift
            readBits(8); // interlacingLeftweight
            uint32_t predType = readBits(4);
            uint32_t quant    = readBits(4);
            uint32_t riceMod  = readBits(3);
            uint32_t numCoefs = readBits(5);
            int16_t coefs[32];
            for (uint32_t i = 0; i < numCoefs; ++i) {
                coefs[i] = static_cast<int16_t>(signExtend(readBits(16), 16));
            }
            (void)predType;
            int readSize = _cfg.sampleSize - static_cast<int>(wastedBytes * 8);
            if (readSize < 1 || readSize > 32) return 0;
            entropyDecode(_predA, static_cast<int>(numSamples), readSize,
                          _cfg.riceInitialHistory, _cfg.riceKModifier,
                          (riceMod * _cfg.riceHistoryMult) / 4);
            unpredict(_predA, _outA, static_cast<int>(numSamples),
                      coefs, static_cast<int>(numCoefs), static_cast<int>(quant), readSize);
            for (uint32_t i = 0; i < numSamples; ++i) {
                int16_t s = static_cast<int16_t>(_outA[i] << (wastedBytes * 8));
                outStereo[i * 2 + 0] = s;
                outStereo[i * 2 + 1] = s;
            }
        } else {
            for (uint32_t i = 0; i < numSamples; ++i) {
                int16_t s = static_cast<int16_t>(readBits(16));
                outStereo[i * 2 + 0] = s;
                outStereo[i * 2 + 1] = s;
            }
        }
        return numSamples;
    }

    // Stereo frame (channels == 1)
    if (!isNotCompressed) {
        uint32_t interlacingShift      = readBits(8);
        uint32_t interlacingLeftweight = readBits(8);
        if (interlacingShift > 31) return 0;

        // Channel A predictor header
        uint32_t predTypeA = readBits(4);
        uint32_t quantA    = readBits(4);
        uint32_t riceModA  = readBits(3);
        uint32_t numCoefsA = readBits(5);
        int16_t coefsA[32];
        for (uint32_t i = 0; i < numCoefsA; ++i) {
            coefsA[i] = static_cast<int16_t>(signExtend(readBits(16), 16));
        }

        // Channel B predictor header
        uint32_t predTypeB = readBits(4);
        uint32_t quantB    = readBits(4);
        uint32_t riceModB  = readBits(3);
        uint32_t numCoefsB = readBits(5);
        int16_t coefsB[32];
        for (uint32_t i = 0; i < numCoefsB; ++i) {
            coefsB[i] = static_cast<int16_t>(signExtend(readBits(16), 16));
        }
        (void)predTypeA;
        (void)predTypeB;

        if (wastedBytes > 0) {
            // Skip wasted bytes for 16-bit AirPlay streams (normally 0)
            for (uint32_t i = 0; i < numSamples; ++i) {
                readBits(static_cast<int>(wastedBytes * 16));
            }
        }

        int readSize = _cfg.sampleSize - static_cast<int>(wastedBytes * 8) + 1;
        if (readSize < 1) return 0;
        if (readSize > 16) readSize = 17;

        entropyDecode(_predA, static_cast<int>(numSamples), readSize,
                      _cfg.riceInitialHistory, _cfg.riceKModifier,
                      static_cast<int>((riceModA * _cfg.riceHistoryMult) / 4));
        unpredict(_predA, _outA, static_cast<int>(numSamples),
                  coefsA, static_cast<int>(numCoefsA), static_cast<int>(quantA), readSize);

        entropyDecode(_predB, static_cast<int>(numSamples), readSize,
                      _cfg.riceInitialHistory, _cfg.riceKModifier,
                      static_cast<int>((riceModB * _cfg.riceHistoryMult) / 4));
        unpredict(_predB, _outB, static_cast<int>(numSamples),
                  coefsB, static_cast<int>(numCoefsB), static_cast<int>(quantB), readSize);

        if (interlacingLeftweight != 0) {
            for (uint32_t i = 0; i < numSamples; ++i) {
                int32_t mid   = _outA[i];
                int32_t side  = _outB[i];
                int32_t right = mid - ((side * static_cast<int32_t>(interlacingLeftweight)) >> interlacingShift);
                int32_t left  = right + side;
                outStereo[i * 2 + 0] = static_cast<int16_t>(left << (wastedBytes * 8));
                outStereo[i * 2 + 1] = static_cast<int16_t>(right << (wastedBytes * 8));
            }
        } else {
            for (uint32_t i = 0; i < numSamples; ++i) {
                outStereo[i * 2 + 0] = static_cast<int16_t>(_outA[i] << (wastedBytes * 8));
                outStereo[i * 2 + 1] = static_cast<int16_t>(_outB[i] << (wastedBytes * 8));
            }
        }
    } else {
        // Uncompressed stereo PCM inside ALAC frame
        for (uint32_t i = 0; i < numSamples; ++i) {
            outStereo[i * 2 + 0] = static_cast<int16_t>(readBits(16));
            outStereo[i * 2 + 1] = static_cast<int16_t>(readBits(16));
        }
    }

    return numSamples;
}
