#include "airplay_raop.h"
#include "alac_decoder.h"
#if __has_include("airport_key.h")
#include "airport_key.h"
#else
#error "include/airport_key.h is missing. Run ./scripts/fetch_airport_key.sh once before building (see README)."
#endif

#include <Arduino.h>
#include <WiFi.h>
#include <esp_heap_caps.h>
#include <esp_system.h>
#include <mdns.h>
#include <lwip/sockets.h>
#include <lwip/netdb.h>
#include <mbedtls/aes.h>
#include <mbedtls/base64.h>
#include <mbedtls/pk.h>
#include <mbedtls/rsa.h>
#include <freertos/semphr.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

static constexpr uint16_t RAOP_RTSP_PORT   = 5000;
static constexpr uint16_t RAOP_DATA_PORT   = 6000;
static constexpr uint16_t RAOP_CTRL_PORT   = 6001;
static constexpr uint16_t RAOP_TIMING_PORT = 6002;

static SemaphoreHandle_t  s_metaMutex = nullptr;
static mbedtls_pk_context s_pkCtx;
static bool               s_rsaReady  = false;
static AlacDecoder        s_alac;
static mbedtls_aes_context s_aesCtx;

static int espRng(void *, unsigned char *buf, size_t len) {
    esp_fill_random(buf, len);
    return 0;
}

static bool initRsaKey() {
    if (s_rsaReady) return true;
    mbedtls_pk_init(&s_pkCtx);
    size_t pemLen = strlen(kAirportRsaPem) + 1;
    int ret = mbedtls_pk_parse_key(
        &s_pkCtx,
        reinterpret_cast<const unsigned char *>(kAirportRsaPem),
        pemLen,
        nullptr,
        0
    );
    if (ret != 0) {
        Serial.printf("[AIRPLAY] RSA key parse failed: -0x%04X\n", -ret);
        return false;
    }
    s_rsaReady = true;
    Serial.printf("[AIRPLAY] RSA key ready (%u-bit)\n",
                  static_cast<unsigned>(mbedtls_pk_get_bitlen(&s_pkCtx)));
    return true;
}

// Base64 decode that tolerates missing trailing '=' padding (standard in AirPlay 1)
static size_t b64DecodeLoose(const char *src, uint8_t *dst, size_t dstCap) {
    if (!src || !dst) return 0;
    size_t len = strlen(src);
    while (len > 0 && (src[len - 1] == '\r' || src[len - 1] == '\n' || src[len - 1] == ' ')) {
        len--;
    }
    char padded[520];
    if (len >= sizeof(padded) - 4) return 0;
    memcpy(padded, src, len);
    while ((len & 3u) != 0) {
        padded[len++] = '=';
    }
    padded[len] = '\0';

    size_t outLen = 0;
    if (mbedtls_base64_decode(dst, dstCap, &outLen,
                              reinterpret_cast<const unsigned char *>(padded), len) != 0) {
        return 0;
    }
    return outLen;
}

static size_t b64EncodeNoPad(const uint8_t *src, size_t srcLen, char *dst, size_t dstCap) {
    size_t outLen = 0;
    if (mbedtls_base64_encode(reinterpret_cast<unsigned char *>(dst), dstCap, &outLen,
                              src, srcLen) != 0) {
        return 0;
    }
    while (outLen > 0 && dst[outLen - 1] == '=') {
        outLen--;
    }
    dst[outLen] = '\0';
    return outLen;
}

static uint32_t readBE32(const uint8_t *p) {
    return (static_cast<uint32_t>(p[0]) << 24) |
           (static_cast<uint32_t>(p[1]) << 16) |
           (static_cast<uint32_t>(p[2]) << 8)  |
           static_cast<uint32_t>(p[3]);
}

bool AirPlayReceiver::begin(const char *deviceName, VolumeCallback onVolume) {
    if (_started) return true;
    if (deviceName && deviceName[0]) {
        strlcpy(_deviceName, deviceName, sizeof(_deviceName));
    }
    _onVolume = onVolume;

    if (!s_metaMutex) {
        s_metaMutex = xSemaphoreCreateMutex();
    }

    // Allocate 256 KB audio ring buffer + 256 KB album art buffer in PSRAM
    _ringBuf = static_cast<int16_t *>(
        heap_caps_malloc(RING_FRAMES * 2 * sizeof(int16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)
    );
    _artBuf = static_cast<uint8_t *>(
        heap_caps_malloc(ART_MAX_BYTES, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)
    );
    if (!_ringBuf || !_artBuf) {
        Serial.println("[AIRPLAY] PSRAM allocation failed");
        return false;
    }

    mbedtls_aes_init(&s_aesCtx);
    initRsaKey();

    AlacConfig defaultAlac{};
    s_alac.configure(defaultAlac);

    xTaskCreatePinnedToCore(
        rtspTaskTrampoline,
        "airplay_rtsp",
        10240,
        this,
        3,
        nullptr,
        1
    );
    xTaskCreatePinnedToCore(
        rtpTaskTrampoline,
        "airplay_rtp",
        6144,
        this,
        5, // Match loftie_audio priority so UDP packets are drained immediately
        nullptr,
        0
    );

    _started = true;
    Serial.println("[AIRPLAY] Receiver tasks started (RTSP :5000, RTP :6000)");
    return true;
}

void AirPlayReceiver::announceMdns() {
    if (_mdnsAdded || !WiFi.isConnected()) return;

    // Disable Wi-Fi modem sleep so DTIM intervals never stall 125-pkt/s UDP audio
    WiFi.setSleep(false);

    uint8_t mac[6];
    WiFi.macAddress(mac);
    char instance[48];
    snprintf(instance, sizeof(instance), "%02X%02X%02X%02X%02X%02X@%s",
             mac[0], mac[1], mac[2], mac[3], mac[4], mac[5], _deviceName);

    mdns_txt_item_t txt[] = {
        {"txtvers", "1"},
        {"ch",      "2"},
        {"cn",      "0,1"},
        {"ek",      "1"},
        {"et",      "0,1"},
        {"md",      "0,1,2"},
        {"pw",      "false"},
        {"sm",      "false"},
        {"sr",      "44100"},
        {"ss",      "16"},
        {"sv",      "false"},
        {"tp",      "UDP"},
        {"vs",      "130.14"},
        {"am",      "Lofted1,1"},
        {"da",      "true"},
        {"vn",      "65537"},
    };

    esp_err_t err = mdns_service_add(
        instance, "_raop", "_tcp", RAOP_RTSP_PORT,
        txt, sizeof(txt) / sizeof(txt[0])
    );
    if (err == ESP_OK) {
        _mdnsAdded = true;
        Serial.printf("[AIRPLAY] Advertised mDNS _raop._tcp as %s\n", instance);
    } else {
        Serial.printf("[AIRPLAY] mdns_service_add failed: %d\n", static_cast<int>(err));
    }
}

void AirPlayReceiver::loop() {
    if (WiFi.isConnected() && !_mdnsAdded) {
        announceMdns();
    }

    int16_t vol = _pendingVolPct;
    if (vol >= 0) {
        _pendingVolPct = -1;
        _volumePct = static_cast<uint8_t>(vol);
        if (s_metaMutex && xSemaphoreTake(s_metaMutex, pdMS_TO_TICKS(5)) == pdTRUE) {
            _state.volumePct = _volumePct;
            xSemaphoreGive(s_metaMutex);
        }
        if (_onVolume) {
            _onVolume(_volumePct);
        }
    }

    // Detect pause (no audio packets for > 1.8 s)
    if (_streaming && (millis() - _lastAudioMs > 1800)) {
        _streaming = false;
        if (s_metaMutex && xSemaphoreTake(s_metaMutex, pdMS_TO_TICKS(5)) == pdTRUE) {
            _state.playing = false;
            xSemaphoreGive(s_metaMutex);
        }
    }
}

void AirPlayReceiver::getState(AirPlayState &out) const {
    if (s_metaMutex && xSemaphoreTake(s_metaMutex, pdMS_TO_TICKS(10)) == pdTRUE) {
        out = _state;
        xSemaphoreGive(s_metaMutex);
    } else {
        out = AirPlayState{};
    }
    out.connected = _connected;
    out.playing   = _streaming;
    out.volumePct = _volumePct;
}

size_t AirPlayReceiver::copyAlbumArt(uint8_t *dst, size_t maxLen, bool &isPng, uint32_t &version) const {
    size_t copied = 0;
    if (s_metaMutex && xSemaphoreTake(s_metaMutex, pdMS_TO_TICKS(20)) == pdTRUE) {
        isPng   = _state.artIsPng;
        version = _state.artVersion;
        if (_artBuf && _state.artLen > 0) {
            copied = (_state.artLen <= maxLen) ? _state.artLen : 0;
            if (copied > 0 && dst) {
                memcpy(dst, _artBuf, copied);
            }
        }
        xSemaphoreGive(s_metaMutex);
    }
    return copied;
}

void AirPlayReceiver::pauseForOta() {
    _otaPaused = true;
    _streaming = false;
    _connected = false;
    flushAudio();
    Serial.println("[AIRPLAY] Paused for OTA firmware upload");
}

void AirPlayReceiver::flushAudio() {
    _ringRead     = _ringWrite;
    _prebuffering = true;
    _recovering   = false;
    _resampleFrac = 0;
    _haveSeq      = false;
}

void AirPlayReceiver::pushPcm44k(const int16_t *stereo, size_t frames) {
    if (!_ringBuf || !stereo || frames == 0) return;

    uint32_t w = _ringWrite;
    uint32_t r = _ringRead;
    uint32_t used = w - r;
    uint32_t freeSpace = (used < RING_FRAMES) ? (RING_FRAMES - 1 - used) : 0;
    if (frames > freeSpace) {
        // Drop oldest frames on overflow so latency never grows unbounded
        uint32_t drop = static_cast<uint32_t>(frames - freeSpace);
        _ringRead = r + drop;
    }

    for (size_t i = 0; i < frames; ++i) {
        uint32_t idx = (w + i) & RING_MASK;
        _ringBuf[idx * 2 + 0] = stereo[i * 2 + 0];
        _ringBuf[idx * 2 + 1] = stereo[i * 2 + 1];
    }
    _ringWrite = w + static_cast<uint32_t>(frames);

    if (_prebuffering && (_ringWrite - _ringRead) >= PREBUF_FRAMES) {
        _prebuffering = false;
    }
}

bool AirPlayReceiver::readStereo48k(int16_t *outStereo, size_t outFrames) {
    if (!_ringBuf || !_connected || _otaPaused) return false;

    uint32_t avail = _ringWrite - _ringRead;
    if (_prebuffering) {
        uint32_t target = _recovering ? RECOVER_FRAMES : PREBUF_FRAMES;
        if (avail < target) return false;
        _prebuffering = false;
        _recovering   = false;
    }

    // Need at least 2 input frames for linear interpolation
    if (avail < 2) {
        _prebuffering = true;
        _recovering   = true;
        return false;
    }

    // Adaptive 16.16 step: nominal 44100/48000 = 60211.2 / 65536.
    // Gently nudge ±0.05% around target fill (PREBUF_FRAMES) to lock to sender's clock.
    uint32_t stepFp = 60211u;
    if (avail > PREBUF_FRAMES + 2205u) {
        stepFp = 60241u; // +0.05% faster consumption
    } else if (avail < PREBUF_FRAMES - 2205u) {
        stepFp = 60181u; // -0.05% slower consumption
    }
    uint32_t r    = _ringRead;
    uint32_t w    = _ringWrite;
    uint32_t frac = _resampleFrac;

    for (size_t i = 0; i < outFrames; ++i) {
        if ((w - r) < 2) {
            // Pad remainder with silence and re-enter prebuffer
            for (size_t j = i; j < outFrames; ++j) {
                outStereo[j * 2 + 0] = 0;
                outStereo[j * 2 + 1] = 0;
            }
            _ringRead     = r;
            _resampleFrac = frac;
            _prebuffering = true;
            _recovering   = true;
            _statUnder++;
            return true;
        }

        uint32_t i0 = r & RING_MASK;
        uint32_t i1 = (r + 1) & RING_MASK;
        int32_t f   = static_cast<int32_t>(frac & 0xFFFFu);

        int32_t l0 = _ringBuf[i0 * 2 + 0];
        int32_t r0 = _ringBuf[i0 * 2 + 1];
        int32_t l1 = _ringBuf[i1 * 2 + 0];
        int32_t r1 = _ringBuf[i1 * 2 + 1];

        int32_t l = l0 + (((l1 - l0) * f) >> 16);
        int32_t rr = r0 + (((r1 - r0) * f) >> 16);

        outStereo[i * 2 + 0] = static_cast<int16_t>(l);
        outStereo[i * 2 + 1] = static_cast<int16_t>(rr);

        frac += stepFp;
        r += (frac >> 16);
        frac &= 0xFFFFu;
    }

    _ringRead     = r;
    _resampleFrac = frac;
    return true;
}

void AirPlayReceiver::parseParameters(const char *body, size_t len) {
    if (!body || len == 0) return;

    const char *p = body;
    const char *end = body + len;
    while (p < end) {
        const char *nl = static_cast<const char *>(memchr(p, '\n', static_cast<size_t>(end - p)));
        size_t lineLen = nl ? static_cast<size_t>(nl - p) : static_cast<size_t>(end - p);
        while (lineLen > 0 && (p[lineLen - 1] == '\r' || p[lineLen - 1] == ' ')) lineLen--;

        if (lineLen > 7 && strncasecmp(p, "volume:", 7) == 0) {
            float db = strtof(p + 7, nullptr);
            uint8_t pct = 0;
            if (db <= -30.0f) {
                pct = 0;
            } else if (db >= 0.0f) {
                pct = 100;
            } else {
                // AirPlay dB scale: -30.0 dB (silent) .. 0.0 dB (full)
                pct = static_cast<uint8_t>(roundf(((db + 30.0f) / 30.0f) * 100.0f));
            }
            _pendingVolPct = pct;
            Serial.printf("[AIRPLAY] Volume: %.1f dB -> %u%%\n", db, pct);
        } else if (lineLen > 9 && strncasecmp(p, "progress:", 9) == 0) {
            unsigned long s = 0, c = 0, e = 0;
            if (sscanf(p + 9, " %lu/%lu/%lu", &s, &c, &e) == 3 && e >= s) {
                uint32_t dur = static_cast<uint32_t>((e - s) / 44100UL);
                uint32_t pos = (c >= s) ? static_cast<uint32_t>((c - s) / 44100UL) : 0;
                if (pos > dur) pos = dur;
                if (s_metaMutex && xSemaphoreTake(s_metaMutex, pdMS_TO_TICKS(10)) == pdTRUE) {
                    _state.progressPosSec = pos;
                    _state.progressDurSec = dur;
                    xSemaphoreGive(s_metaMutex);
                }
            }
        }

        if (!nl) break;
        p = nl + 1;
    }
}

static void walkDmap(const uint8_t *p, size_t rem,
                     char *title, size_t titleCap,
                     char *artist, size_t artistCap,
                     char *album, size_t albumCap,
                     bool &gotAny, int depth = 0) {
    if (depth > 6) return;
    size_t off = 0;
    while (off + 8 <= rem) {
        const char *tag = reinterpret_cast<const char *>(p + off);
        uint32_t alen = readBE32(p + off + 4);
        off += 8;
        if (alen > rem - off) break;

        if (memcmp(tag, "mlit", 4) == 0 || memcmp(tag, "mlcl", 4) == 0 || memcmp(tag, "mdcl", 4) == 0) {
            walkDmap(p + off, alen, title, titleCap, artist, artistCap, album, albumCap, gotAny, depth + 1);
        } else if (memcmp(tag, "minm", 4) == 0) {
            size_t n = (alen < titleCap - 1) ? alen : (titleCap - 1);
            memcpy(title, p + off, n);
            title[n] = '\0';
            gotAny = true;
        } else if (memcmp(tag, "asar", 4) == 0) {
            size_t n = (alen < artistCap - 1) ? alen : (artistCap - 1);
            memcpy(artist, p + off, n);
            artist[n] = '\0';
            gotAny = true;
        } else if (memcmp(tag, "asal", 4) == 0) {
            size_t n = (alen < albumCap - 1) ? alen : (albumCap - 1);
            memcpy(album, p + off, n);
            album[n] = '\0';
            gotAny = true;
        }
        off += alen;
    }
}

void AirPlayReceiver::parseDmap(const uint8_t *buf, size_t len) {
    char title[96]  = "";
    char artist[96] = "";
    char album[96]  = "";
    bool gotAny     = false;

    walkDmap(buf, len, title, sizeof(title), artist, sizeof(artist), album, sizeof(album), gotAny);

    if (gotAny && s_metaMutex && xSemaphoreTake(s_metaMutex, pdMS_TO_TICKS(20)) == pdTRUE) {
        if (title[0])  strlcpy(_state.title, title, sizeof(_state.title));
        if (artist[0]) strlcpy(_state.artist, artist, sizeof(_state.artist));
        if (album[0])  strlcpy(_state.album, album, sizeof(_state.album));
        _state.metaVersion++;
        xSemaphoreGive(s_metaMutex);
        Serial.printf("[AIRPLAY] Now Playing: \"%s\" - %s (%s)\n",
                      title, artist, album);
    }
}

void AirPlayReceiver::rtpTaskTrampoline(void *arg) {
    static_cast<AirPlayReceiver *>(arg)->rtpTaskLoop();
}

void AirPlayReceiver::rtpTaskLoop() {
    while (!WiFi.isConnected()) {
        vTaskDelay(pdMS_TO_TICKS(250));
    }

    int dataSock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    int ctrlSock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    int timeSock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);

    auto bindUdp = [](int sock, uint16_t port) {
        if (sock < 0) return;
        int reuse = 1;
        setsockopt(sock, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));
        struct sockaddr_in addr{};
        addr.sin_family      = AF_INET;
        addr.sin_addr.s_addr = htonl(INADDR_ANY);
        addr.sin_port        = htons(port);
        bind(sock, reinterpret_cast<struct sockaddr *>(&addr), sizeof(addr));
    };

    bindUdp(dataSock, RAOP_DATA_PORT);
    bindUdp(ctrlSock, RAOP_CTRL_PORT);
    bindUdp(timeSock, RAOP_TIMING_PORT);

    // 10 ms receive timeout + 64 KB UDP socket buffer to absorb Wi-Fi bursts
    struct timeval tv{};
    tv.tv_sec  = 0;
    tv.tv_usec = 10000;
    if (dataSock >= 0) {
        setsockopt(dataSock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
        int rcvBuf = 65536;
        setsockopt(dataSock, SOL_SOCKET, SO_RCVBUF, &rcvBuf, sizeof(rcvBuf));
    }

    // Keep hot RTP packet & PCM decode buffers (~8 KB) in fast internal SRAM
    uint8_t *pktBuf = static_cast<uint8_t *>(
        heap_caps_malloc(2048, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)
    );
    uint8_t *decBuf = static_cast<uint8_t *>(
        heap_caps_malloc(2048, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)
    );
    int16_t *pcmBuf = static_cast<int16_t *>(
        heap_caps_malloc(1024 * 2 * sizeof(int16_t), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)
    );

    if (!pktBuf || !decBuf || !pcmBuf) {
        Serial.println("[AIRPLAY] RTP buffer alloc failed");
        vTaskDelete(nullptr);
        return;
    }

    for (;;) {
        if (!_connected || _otaPaused || dataSock < 0) {
            vTaskDelay(pdMS_TO_TICKS(30));
            continue;
        }

        // Non-blocking drain of control/timing sockets to avoid ICMP port-unreachable
        if (ctrlSock >= 0) {
            uint8_t tmp[64];
            recv(ctrlSock, tmp, sizeof(tmp), MSG_DONTWAIT);
        }
        if (timeSock >= 0) {
            uint8_t tmp[64];
            struct sockaddr_in from{};
            socklen_t fromLen = sizeof(from);
            int n = recvfrom(timeSock, tmp, sizeof(tmp), MSG_DONTWAIT,
                             reinterpret_cast<struct sockaddr *>(&from), &fromLen);
            if (n == 32 && (tmp[1] & 0x7F) == 0x52) {
                // Minimal NTP timing response (payload type 0x53)
                tmp[1] = 0xD3;
                memcpy(tmp + 8, tmp + 24, 8);
                uint32_t ms = millis();
                uint32_t sec = ms / 1000;
                uint32_t frac = static_cast<uint32_t>((static_cast<uint64_t>(ms % 1000) << 32) / 1000);
                uint8_t ts[8] = {
                    static_cast<uint8_t>(sec >> 24), static_cast<uint8_t>(sec >> 16),
                    static_cast<uint8_t>(sec >> 8),  static_cast<uint8_t>(sec),
                    static_cast<uint8_t>(frac >> 24), static_cast<uint8_t>(frac >> 16),
                    static_cast<uint8_t>(frac >> 8),  static_cast<uint8_t>(frac)
                };
                memcpy(tmp + 16, ts, 8);
                memcpy(tmp + 24, ts, 8);
                sendto(timeSock, tmp, 32, 0, reinterpret_cast<struct sockaddr *>(&from), fromLen);
            }
        }

        int n = recv(dataSock, pktBuf, 2048, 0);
        if (n <= 12) continue;

        uint8_t pt = pktBuf[1] & 0x7Fu;
        const uint8_t *rtpHdr  = nullptr;
        const uint8_t *payload = nullptr;
        size_t payLen = 0;

        if (pt == 0x60) {
            // Standard RAOP audio packet (12-byte RTP header)
            rtpHdr  = pktBuf;
            payload = pktBuf + 12;
            payLen  = static_cast<size_t>(n - 12);
        } else if (pt == 0x56 && n > 16) {
            // Retransmitted audio packet (4-byte wrapper + 12-byte RTP header)
            rtpHdr  = pktBuf + 4;
            payload = pktBuf + 16;
            payLen  = static_cast<size_t>(n - 16);
        } else {
            continue;
        }

        uint16_t seq = (static_cast<uint16_t>(rtpHdr[2]) << 8) | rtpHdr[3];
        if (_flushActive) {
            // Discard stale in-flight UDP packets from before the FLUSH watermark
            if (static_cast<int16_t>(seq - _flushSeq) < 0) {
                continue;
            }
            _flushActive = false;
            _haveSeq     = false;
        }
        if (_haveSeq) {
            int16_t delta = static_cast<int16_t>(seq - _lastSeq);
            if (delta <= 0) {
                // Duplicate or late out-of-order packet — drop instead of injecting stale audio
                _statOoo++;
                continue;
            }
            if (delta > 1) {
                _statDrop += static_cast<uint32_t>(delta - 1);
            }
        }
        _haveSeq = true;
        _lastSeq = seq;
        _statRx++;

        static uint32_t lastStatMs = 0;
        uint32_t nowMs = millis();
        if (nowMs - lastStatMs >= 5000) {
            lastStatMs = nowMs;
            Serial.printf("[AIRPLAY] stats: rx=%lu drop=%lu ooo=%lu under=%lu buf=%lu\n",
                          static_cast<unsigned long>(_statRx),
                          static_cast<unsigned long>(_statDrop),
                          static_cast<unsigned long>(_statOoo),
                          static_cast<unsigned long>(_statUnder),
                          static_cast<unsigned long>(_ringWrite - _ringRead));
        }

        const uint8_t *audioIn = payload;
        if (_encrypted) {
            size_t blocksLen = payLen & ~static_cast<size_t>(15);
            uint8_t iv[16];
            memcpy(iv, _aesIv, 16);
            if (blocksLen > 0) {
                mbedtls_aes_crypt_cbc(&s_aesCtx, MBEDTLS_AES_DECRYPT, blocksLen, iv, payload, decBuf);
            }
            if (payLen > blocksLen) {
                memcpy(decBuf + blocksLen, payload + blocksLen, payLen - blocksLen);
            }
            audioIn = decBuf;
        }

        size_t frames = 0;
        if (_useAlac) {
            frames = s_alac.decodeFrame(audioIn, payLen, pcmBuf, 1024);
        } else {
            // Raw L16 big-endian stereo PCM
            frames = payLen / 4;
            if (frames > 1024) frames = 1024;
            for (size_t i = 0; i < frames * 2; ++i) {
                int16_t s = static_cast<int16_t>((audioIn[i * 2] << 8) | audioIn[i * 2 + 1]);
                pcmBuf[i] = s;
            }
        }

        if (frames > 0) {
            pushPcm44k(pcmBuf, frames);
            _lastAudioMs = millis();
            if (!_streaming) {
                _streaming = true;
                if (s_metaMutex && xSemaphoreTake(s_metaMutex, pdMS_TO_TICKS(5)) == pdTRUE) {
                    _state.playing = true;
                    xSemaphoreGive(s_metaMutex);
                }
            }
        }
    }
}

static bool readExact(int fd, uint8_t *buf, size_t len) {
    size_t got = 0;
    bool paceLarge = (len > 4096);
    while (got < len) {
        size_t req = len - got;
        if (paceLarge && req > 4096) req = 4096;
        int r = recv(fd, buf + got, req, 0);
        if (r <= 0) return false;
        got += static_cast<size_t>(r);
        if (paceLarge && got < len) {
            // Pace large album-art TCP downloads so lwIP & UDP audio packets never starve
            vTaskDelay(pdMS_TO_TICKS(2));
        }
    }
    return true;
}

static bool readHeaders(int fd, char *hdrBuf, size_t maxLen, size_t &outLen) {
    outLen = 0;
    while (outLen + 1 < maxLen) {
        char c = 0;
        int r = recv(fd, &c, 1, 0);
        if (r <= 0) return false;
        hdrBuf[outLen++] = c;
        hdrBuf[outLen]   = '\0';
        if (outLen >= 4 &&
            hdrBuf[outLen - 4] == '\r' && hdrBuf[outLen - 3] == '\n' &&
            hdrBuf[outLen - 2] == '\r' && hdrBuf[outLen - 1] == '\n') {
            return true;
        }
    }
    return false;
}

static bool getHeaderValue(const char *headers, const char *name, char *out, size_t outCap) {
    size_t nameLen = strlen(name);
    const char *p = headers;
    while (*p) {
        const char *eol = strstr(p, "\r\n");
        size_t lineLen = eol ? static_cast<size_t>(eol - p) : strlen(p);
        if (lineLen > nameLen + 1 &&
            strncasecmp(p, name, nameLen) == 0 &&
            p[nameLen] == ':') {
            const char *v = p + nameLen + 1;
            while (*v == ' ' || *v == '\t') v++;
            size_t vLen = static_cast<size_t>((p + lineLen) - v);
            if (vLen >= outCap) vLen = outCap - 1;
            memcpy(out, v, vLen);
            out[vLen] = '\0';
            return true;
        }
        if (!eol) break;
        p = eol + 2;
    }
    return false;
}

void AirPlayReceiver::rtspTaskTrampoline(void *arg) {
    static_cast<AirPlayReceiver *>(arg)->rtspTaskLoop();
}

void AirPlayReceiver::rtspTaskLoop() {
    while (!WiFi.isConnected()) {
        vTaskDelay(pdMS_TO_TICKS(250));
    }

    int srv = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (srv < 0) {
        Serial.println("[AIRPLAY] RTSP socket failed");
        vTaskDelete(nullptr);
        return;
    }

    int reuse = 1;
    setsockopt(srv, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));

    struct sockaddr_in addr{};
    addr.sin_family      = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port        = htons(RAOP_RTSP_PORT);
    if (bind(srv, reinterpret_cast<struct sockaddr *>(&addr), sizeof(addr)) != 0 ||
        listen(srv, 2) != 0) {
        Serial.println("[AIRPLAY] RTSP bind/listen failed");
        close(srv);
        vTaskDelete(nullptr);
        return;
    }

    char *hdrBuf = static_cast<char *>(
        heap_caps_malloc(4096, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)
    );
    uint8_t *bodyBuf = static_cast<uint8_t *>(
        heap_caps_malloc(ART_MAX_BYTES + 1, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)
    );
    if (!hdrBuf || !bodyBuf) {
        Serial.println("[AIRPLAY] RTSP buffer alloc failed");
        close(srv);
        vTaskDelete(nullptr);
        return;
    }

    for (;;) {
        struct sockaddr_in cliAddr{};
        socklen_t cliLen = sizeof(cliAddr);
        int cli = accept(srv, reinterpret_cast<struct sockaddr *>(&cliAddr), &cliLen);
        if (cli < 0) {
            vTaskDelay(pdMS_TO_TICKS(50));
            continue;
        }

        Serial.println("[AIRPLAY] RTSP client connected");
        int keepAlive = 1;
        setsockopt(cli, SOL_SOCKET, SO_KEEPALIVE, &keepAlive, sizeof(keepAlive));
        // Close idle/half-open connections after 60s (AirPlay sends OPTIONS keepalives every few seconds)
        struct timeval cliTv{};
        cliTv.tv_sec  = 60;
        cliTv.tv_usec = 0;
        setsockopt(cli, SOL_SOCKET, SO_RCVTIMEO, &cliTv, sizeof(cliTv));

        for (;;) {
            size_t hdrLen = 0;
            if (!readHeaders(cli, hdrBuf, 4096, hdrLen)) {
                break;
            }

            char method[24] = "";
            sscanf(hdrBuf, "%23s", method);

            char cseq[16] = "1";
            getHeaderValue(hdrBuf, "CSeq", cseq, sizeof(cseq));

            char contentType[64] = "";
            getHeaderValue(hdrBuf, "Content-Type", contentType, sizeof(contentType));

            char contentLenStr[16] = "";
            size_t contentLen = 0;
            if (getHeaderValue(hdrBuf, "Content-Length", contentLenStr, sizeof(contentLenStr))) {
                contentLen = static_cast<size_t>(strtoul(contentLenStr, nullptr, 10));
            }
            Serial.printf("[AIRPLAY] RTSP << %s (CSeq=%s, len=%u, ct=%s)\n",
                          method, cseq, static_cast<unsigned>(contentLen), contentType);

            bool bodyOk = true;
            bodyBuf[0] = '\0';
            if (contentLen > 0) {
                if (contentLen <= ART_MAX_BYTES) {
                    bodyOk = readExact(cli, bodyBuf, contentLen);
                    bodyBuf[contentLen] = '\0';
                } else {
                    // Drain oversized payload safely
                    size_t rem = contentLen;
                    uint8_t drain[512];
                    while (rem > 0) {
                        size_t chunk = (rem > sizeof(drain)) ? sizeof(drain) : rem;
                        if (!readExact(cli, drain, chunk)) { bodyOk = false; break; }
                        rem -= chunk;
                    }
                    contentLen = 0;
                    bodyBuf[0] = '\0';
                }
            }
            if (!bodyOk) break;

            char resp[1024];
            int respLen = 0;

            if (strcmp(method, "OPTIONS") == 0) {
                char challenge[128] = "";
                char appleRespLine[420] = "";
                if (s_rsaReady && getHeaderValue(hdrBuf, "Apple-Challenge", challenge, sizeof(challenge))) {
                    uint8_t chalRaw[32];
                    memset(chalRaw, 0, sizeof(chalRaw));
                    size_t cLen = b64DecodeLoose(challenge, chalRaw, 16);

                    // Append 4-byte local IPv4 + 6-byte MAC, zero-padded to 32 bytes
                    IPAddress ip = WiFi.localIP();
                    uint8_t ipBytes[4] = { ip[0], ip[1], ip[2], ip[3] };
                    uint8_t mac[6];
                    WiFi.macAddress(mac);

                    size_t pos = cLen;
                    if (pos + 4 <= 32) { memcpy(chalRaw + pos, ipBytes, 4); pos += 4; }
                    if (pos + 6 <= 32) { memcpy(chalRaw + pos, mac, 6);     pos += 6; }
                    size_t signLen = (pos < 32) ? 32 : pos;

                    mbedtls_rsa_context *rsa = mbedtls_pk_rsa(s_pkCtx);
                    size_t rsaLen = mbedtls_rsa_get_len(rsa);
                    mbedtls_rsa_set_padding(rsa, MBEDTLS_RSA_PKCS_V15, MBEDTLS_MD_NONE);
                    uint8_t sig[256];
                    int ret = (rsaLen <= sizeof(sig))
                        ? mbedtls_rsa_rsassa_pkcs1_v15_sign(
                              rsa, espRng, nullptr, MBEDTLS_RSA_PRIVATE,
                              MBEDTLS_MD_NONE, static_cast<unsigned int>(signLen), chalRaw, sig)
                        : -1;
                    if (ret == 0) {
                        char b64Sig[380];
                        b64EncodeNoPad(sig, rsaLen, b64Sig, sizeof(b64Sig));
                        snprintf(appleRespLine, sizeof(appleRespLine), "Apple-Response: %s\r\n", b64Sig);
                        Serial.printf("[AIRPLAY] OPTIONS signed Apple-Challenge (rsaLen=%u)\n",
                                      static_cast<unsigned>(rsaLen));
                    } else {
                        Serial.printf("[AIRPLAY] OPTIONS RSA sign failed: -0x%04X\n", -ret);
                    }
                }

                respLen = snprintf(resp, sizeof(resp),
                    "RTSP/1.0 200 OK\r\n"
                    "CSeq: %s\r\n"
                    "%s"
                    "Public: ANNOUNCE, SETUP, RECORD, PAUSE, FLUSH, TEARDOWN, OPTIONS, GET_PARAMETER, SET_PARAMETER\r\n"
                    "Server: AirTunes/130.14\r\n"
                    "\r\n",
                    cseq, appleRespLine
                );
            } else if (strcmp(method, "ANNOUNCE") == 0) {
                _useAlac   = true;
                _encrypted = false;
                AlacConfig ac{};

                const char *sdp = reinterpret_cast<const char *>(bodyBuf);
                const char *p = sdp;
                while (p && *p) {
                    const char *nl = strchr(p, '\n');
                    size_t l = nl ? static_cast<size_t>(nl - p) : strlen(p);
                    while (l > 0 && p[l - 1] == '\r') l--;

                    if (l > 11 && strncmp(p, "a=rtpmap:96", 11) == 0) {
                        if (strstr(p, "L16") && (!nl || strstr(p, "L16") < nl)) {
                            _useAlac = false;
                        }
                    } else if (l > 9 && strncmp(p, "a=fmtp:96", 9) == 0) {
                        unsigned fl = 352, cv = 0, ss = 16, hm = 40, ih = 10, km = 14, ch = 2, mr = 255, mfb = 0, abr = 0, sr = 44100;
                        if (sscanf(p + 9, " %u %u %u %u %u %u %u %u %u %u %u",
                                   &fl, &cv, &ss, &hm, &ih, &km, &ch, &mr, &mfb, &abr, &sr) >= 7) {
                            ac.frameLength        = fl;
                            ac.compatibleVersion  = cv;
                            ac.sampleSize         = ss;
                            ac.riceHistoryMult    = hm;
                            ac.riceInitialHistory = ih;
                            ac.riceKModifier      = km;
                            ac.channels           = ch;
                            ac.maxRun             = mr;
                            ac.maxFrameBytes      = mfb;
                            ac.avgBitRate         = abr;
                            ac.sampleRate         = sr;
                        }
                    } else if (l > 12 && strncmp(p, "a=rsaaeskey:", 12) == 0 && s_rsaReady) {
                        char b64[512];
                        size_t n = (l - 12 < sizeof(b64) - 1) ? (l - 12) : (sizeof(b64) - 1);
                        memcpy(b64, p + 12, n);
                        b64[n] = '\0';
                        uint8_t encKey[256];
                        size_t encLen = b64DecodeLoose(b64, encKey, sizeof(encKey));
                        if (encLen > 0) {
                            mbedtls_rsa_context *rsa = mbedtls_pk_rsa(s_pkCtx);
                            mbedtls_rsa_set_padding(rsa, MBEDTLS_RSA_PKCS_V21, MBEDTLS_MD_SHA1);
                            size_t outLen = 0;
                            int ret = mbedtls_rsa_rsaes_oaep_decrypt(
                                rsa, espRng, nullptr, MBEDTLS_RSA_PRIVATE,
                                nullptr, 0, &outLen, encKey, _aesKey, sizeof(_aesKey)
                            );
                            if (ret == 0 && outLen == 16) {
                                mbedtls_aes_setkey_dec(&s_aesCtx, _aesKey, 128);
                                _encrypted = true;
                                Serial.println("[AIRPLAY] AES-128 key decrypted OK");
                            } else {
                                Serial.printf("[AIRPLAY] RSA OAEP decrypt failed: -0x%04X (len=%u)\n",
                                              -ret, static_cast<unsigned>(outLen));
                            }
                        }
                    } else if (l > 8 && strncmp(p, "a=aesiv:", 8) == 0) {
                        char b64[64];
                        size_t n = (l - 8 < sizeof(b64) - 1) ? (l - 8) : (sizeof(b64) - 1);
                        memcpy(b64, p + 8, n);
                        b64[n] = '\0';
                        b64DecodeLoose(b64, _aesIv, sizeof(_aesIv));
                    }

                    if (!nl) break;
                    p = nl + 1;
                }

                s_alac.configure(ac);
                flushAudio();

                // Reset previous track metadata on new session
                if (s_metaMutex && xSemaphoreTake(s_metaMutex, pdMS_TO_TICKS(20)) == pdTRUE) {
                    _state.title[0]  = '\0';
                    _state.artist[0] = '\0';
                    _state.album[0]  = '\0';
                    _state.progressPosSec = 0;
                    _state.progressDurSec = 0;
                    _state.artLen    = 0;
                    _state.metaVersion++;
                    _state.artVersion++;
                    xSemaphoreGive(s_metaMutex);
                }

                respLen = snprintf(resp, sizeof(resp),
                    "RTSP/1.0 200 OK\r\n"
                    "CSeq: %s\r\n"
                    "Server: AirTunes/130.14\r\n"
                    "\r\n", cseq
                );
            } else if (strcmp(method, "SETUP") == 0) {
                _connected = true;
                _pendingVolPct = _volumePct;
                respLen = snprintf(resp, sizeof(resp),
                    "RTSP/1.0 200 OK\r\n"
                    "CSeq: %s\r\n"
                    "Transport: RTP/AVP/UDP;unicast;mode=record;server_port=%u;control_port=%u;timing_port=%u\r\n"
                    "Session: 1\r\n"
                    "Audio-Jack-Status: connected; type=analog\r\n"
                    "Server: AirTunes/130.14\r\n"
                    "\r\n",
                    cseq, RAOP_DATA_PORT, RAOP_CTRL_PORT, RAOP_TIMING_PORT
                );
            } else if (strcmp(method, "RECORD") == 0) {
                flushAudio();
                _flushActive   = false;
                _connected     = true;
                _pendingVolPct = _volumePct;
                _lastAudioMs   = millis();
                respLen = snprintf(resp, sizeof(resp),
                    "RTSP/1.0 200 OK\r\n"
                    "CSeq: %s\r\n"
                    "Audio-Latency: 11025\r\n"
                    "Server: AirTunes/130.14\r\n"
                    "\r\n", cseq
                );
            } else if (strcmp(method, "FLUSH") == 0) {
                char rtpInfo[128] = "";
                if (getHeaderValue(hdrBuf, "RTP-Info", rtpInfo, sizeof(rtpInfo))) {
                    const char *sp = strstr(rtpInfo, "seq=");
                    if (sp) {
                        _flushSeq    = static_cast<uint16_t>(strtoul(sp + 4, nullptr, 10));
                        _flushActive = true;
                    }
                }
                flushAudio();
                respLen = snprintf(resp, sizeof(resp),
                    "RTSP/1.0 200 OK\r\n"
                    "CSeq: %s\r\n"
                    "Server: AirTunes/130.14\r\n"
                    "\r\n", cseq
                );
            } else if (strcmp(method, "GET_PARAMETER") == 0) {
                char paramBody[64] = "";
                if (contentLen == 0 ||
                    strstr(reinterpret_cast<const char *>(bodyBuf), "volume") != nullptr) {
                    float db = (_volumePct == 0)
                        ? -144.0f
                        : (-30.0f + (static_cast<float>(_volumePct) / 100.0f) * 30.0f);
                    snprintf(paramBody, sizeof(paramBody), "volume: %.6f\r\n", db);
                }
                size_t pLen = strlen(paramBody);
                respLen = snprintf(resp, sizeof(resp),
                    "RTSP/1.0 200 OK\r\n"
                    "CSeq: %s\r\n"
                    "Content-Type: text/parameters\r\n"
                    "Content-Length: %u\r\n"
                    "Server: AirTunes/130.14\r\n"
                    "\r\n"
                    "%s",
                    cseq, static_cast<unsigned>(pLen), paramBody
                );
            } else if (strcmp(method, "SET_PARAMETER") == 0) {
                if (contentLen > 0) {
                    if (strncasecmp(contentType, "text/parameters", 15) == 0) {
                        parseParameters(reinterpret_cast<const char *>(bodyBuf), contentLen);
                    } else if (strncasecmp(contentType, "application/x-dmap-tagged", 25) == 0) {
                        parseDmap(bodyBuf, contentLen);
                    } else if (strncasecmp(contentType, "image/jpeg", 10) == 0 ||
                               strncasecmp(contentType, "image/png", 9) == 0) {
                        bool isPng = (strncasecmp(contentType, "image/png", 9) == 0);
                        if (s_metaMutex && xSemaphoreTake(s_metaMutex, pdMS_TO_TICKS(50)) == pdTRUE) {
                            memcpy(_artBuf, bodyBuf, contentLen);
                            _state.artLen   = contentLen;
                            _state.artIsPng = isPng;
                            _state.artVersion++;
                            xSemaphoreGive(s_metaMutex);
                            Serial.printf("[AIRPLAY] Album art received (%u bytes, %s)\n",
                                          static_cast<unsigned>(contentLen), isPng ? "PNG" : "JPEG");
                        }
                    }
                }
                respLen = snprintf(resp, sizeof(resp),
                    "RTSP/1.0 200 OK\r\n"
                    "CSeq: %s\r\n"
                    "Server: AirTunes/130.14\r\n"
                    "\r\n", cseq
                );
            } else if (strcmp(method, "TEARDOWN") == 0) {
                _streaming = false;
                _connected = false;
                flushAudio();
                respLen = snprintf(resp, sizeof(resp),
                    "RTSP/1.0 200 OK\r\n"
                    "CSeq: %s\r\n"
                    "Connection: close\r\n"
                    "Server: AirTunes/130.14\r\n"
                    "\r\n", cseq
                );
                send(cli, resp, respLen, 0);
                break;
            } else {
                respLen = snprintf(resp, sizeof(resp),
                    "RTSP/1.0 200 OK\r\n"
                    "CSeq: %s\r\n"
                    "Server: AirTunes/130.14\r\n"
                    "\r\n", cseq
                );
            }

            if (respLen > 0) {
                if (respLen >= static_cast<int>(sizeof(resp))) {
                    respLen = static_cast<int>(sizeof(resp)) - 1;
                }
                send(cli, resp, respLen, 0);
            }
        }

        Serial.println("[AIRPLAY] RTSP client disconnected");
        close(cli);
        _streaming = false;
        _connected = false;
        flushAudio();
        if (s_metaMutex && xSemaphoreTake(s_metaMutex, pdMS_TO_TICKS(20)) == pdTRUE) {
            _state.connected = false;
            _state.playing   = false;
            xSemaphoreGive(s_metaMutex);
        }
    }
}
