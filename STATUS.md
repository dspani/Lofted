# Lofted — Project Status

**Last Updated:** 2026-12-19  
**Target Hardware:** Loftie Alarm Clock (`Loftie_M11` / `Loftie_P6`, `ESP32-WROVER-B MFN16R8`, 16 MB Flash, 8 MB PSRAM)

---

## Project Goal
Replace the stock cloud-dependent Loftie firmware with a fast, standalone custom C++ alarm clock firmware focused on:
- **Custom Clock Screens & Fonts:** Switchable clock faces with crisp anti-aliased typography and live animations on the `240×320` color `ST7789` display.
- **Ultra-Dark Lowest Screen Dimming:** Dim significantly darker than stock by combining hardware step 1 (`U400` 1-wire dimmer on `GPIO 33`) with software RGB pixel scaling and deep-red night mode, plus true hardware blackout.
- **Smooth Variable Nightlight Dimmer:** Full 11-bit ultrasonic (19.5 kHz, 2048-step) gamma-corrected PWM dimming on the base warm-white LED ring (`GPIO 19`), replacing stock's 4 coarse steps with zero audio interference.
- **Full Alarm Clock Functionality:** Offline-resilient timekeeping (Wi-Fi NTP + onboard `PCF8563` RTC), physical top-button controls (`PCA9555`), alarm scheduling & dismiss, clean audio playback through `I2S0` → `NPCA110B` → `HT8691R`, local Web UI, and wireless OTA updates (100% local, zero cloud).

---

## Completed Work

### M0 — Golden Backup & Hardware Reverse-Engineering (Done)
- **Full 16 MB Stock Flash Backup:** Write-protected at `backups/loftie_full_dump.bin` (unencrypted, SHA-256 `e96c925edb6870dbc72fbd37db99b32f84644219b89e8f84cee9b4cb43ada7a0`).
- **Stock Boot Log:** Captured in `backups/stock_boot.log` (`0010_2.4.3`, ESP-IDF `v5.1.1`).
- **Hardware Pinout:** Fully extracted from `ota_0` disassembly and documented in `HARDWARE.md`.

### M1 — Hardware Bring-Up (Done)
- Verified `ST7789` SPI2 display + `GPIO 33` 1-wire dimmer + ultra-dark RGB scaling, `GPIO 19` ultrasonic gamma nightlight, `PCA9555` (`0x20`) buttons & `HT8691R` amp mute (`P1.3 = LOW`, zero speaker hum), `PCF8563` (`0x51`) RTC, and `ADC1` sensors.

### M2 — Clock UI, Custom Faces, Local Web UI & Wireless OTA (Done)
- **7 Switchable Clock Faces** (`src/clock_faces.cpp`):
  1. **Minimal Modern** (`DejaVu72` geometric sans-serif + alarm/nightlight pills)
  2. **Editorial Serif** (`FreeSerifBold` warm typography + gold hairline divider)
  3. **Retro Nixie** (`Font8` glowing amber 7-segment numerals + ghost segments)
  4. **Ultra-Dark Night** (bare-minimum deep dim crimson/amber time only)
  5. **Orbital Horizon** (live solar/lunar celestial arc + twinkling stars + 60s rim arc)
  6. **Live Weather** (pure-black background with 15 FPS animated floating weather — clouds, rain, snow, sunbeams, moon/stars, lightning — powered by Open-Meteo with custom City/ZIP geocoding in `src/weather.cpp`)
  7. **Analog Chrono** (precision Swiss-railway/Braun dial + red lollipop second hand + 3 o'clock date window)
- **Local Web UI & Wireless OTA** (`src/net_web.cpp`, `platformio.ini` `[env:lofted_ota]`):
  - Hosted at `http://lofted.local` (with `Lofted-Clock` AP fallback).
  - Live controls for Screen Brightness (`0%` blackout → `1%–20%` ultra-dark → `100%`), ultrasonic Warm Nightlight slider, Face switcher, Deep Red / 24H / °F-°C / Rotation toggles, Weather Location picker, dynamic Alarms list (configured alarms with `✕` + 1 blank `+` row, Enter-to-submit), variable Snooze Duration (`1–30 min`), Wake-Up Nightlight Fade (`5s–5m`), and wireless OTA (`pio run -e lofted_ota -t upload` or browser upload).

### M3 — Audio & Alarm Engine (Verified Audio; Scheduled Alarm Ready to Test)
- **Stock DSP Init Extracted:** Extracted the exact 5.2 KB `NPCA110B` (`0x73`) MaxxAudio DSP init blobs and 13-step logarithmic hardware volume table from `ota_0` into `include/npca110b_blobs.h`.
- **Clean 48 kHz I2S0 Audio Pipeline (`src/audio_engine.cpp`):**
  - 48 kHz APLL, 32-bit I2S slots (`64×Fs` BCLK) with `I2S_MCLK_MULTIPLE_256` and `i2s_write_expand(16→32)` on a dedicated high-priority FreeRTOS task.
  - Thread-safe `HT8691R` (`PCA9555 P1.3`) unmute-on-play / auto-mute-on-idle (zero hum when idle).
  - 3 linearly interpolated synthesized wake-up tones (**Morning Bell**, **Gentle Chord**, **Classic Chime**), hardware+PCM volume control, Web UI **Test Sound** and **Stop / Dismiss** buttons — **verified clean on speaker**.
  - **Pending verification:** End-to-end live test of a scheduled alarm triggering (gentle wake-up light ramp + looping alarm audio + button/Web UI dismiss).

### M4 — AirPlay 1 (RAOP) Wireless Speaker & Now Playing Mode (Done)
- **Standalone AirPlay 1 Receiver (`src/airplay_raop.cpp`, `src/alac_decoder.cpp`):**
  - Advertises `_raop._tcp` (`Lofted`) over mDNS with RSA `Apple-Challenge` signing, AES-128-CBC audio decryption, bit-exact CoreAudio-verified ALAC & L16 PCM decoding, adaptive 44.1→48 kHz clock-drift resampling, RTP sequence filtering + `FLUSH` watermark tracking, and paced album-art TCP downloads.
  - Full `NPCA110B` hardware volume control (`0xAD87` + `0xAD86` latch strobe) with logarithmic volume curve (`0x28..0x44`), auto-pause on OTA firmware uploads, and nightlight forced off on boot.
  - **Now Playing Speaker Mode (`src/clock_faces.cpp`):** Auto-switches on AirPlay connect to display JPEG/PNG album art (up to 768 KB in PSRAM), song title, artist, album, progress bar, live clock time, and volume (top button 1 toggles back to clock faces).

---

## Roadmap

| Milestone | Scope | Status |
| :--- | :--- | :--- |
| **M0: Backup & Pinout** | 16 MB flash dump, boot log capture, `HARDWARE.md` | **Done** |
| **M1: Hardware Bring-Up** | Display, dimming, nightlight, amp mute, I2C/RTC/ADC | **Done** |
| **M2: Clock UI, Weather & Wireless OTA** | 7 custom faces, pure-black animated weather, NVS settings, local Web UI, OTA | **Done** |
| **M3: Audio & Alarm Engine** | `NPCA110B` + `I2S0` + `HT8691R` audio, 3 wake-up chimes, volume & Web UI controls | **Done** *(scheduled alarm trigger ready for live test)* |
| **M4: AirPlay 1 Wireless Speaker** | Standalone RAOP receiver, bit-exact ALAC decoder, Now Playing album art & metadata, logarithmic hardware volume, OTA auto-pause | **Done** |
| **M5: Polish & Extras (Optional)** | Day-of-week alarm picker, ambient-light auto-dimming (`ADC1`), internal LittleFS SD card MP3 playback | **Planned** |
