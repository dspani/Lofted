# Lofted

Custom standalone C++ firmware for the **Loftie Alarm Clock** (`ESP32-WROVER-B MFN16R8`, 16 MB Flash, 8 MB PSRAM) — 100% local, zero cloud.

## Features
- **7 Switchable Clock Faces** (`ST7789` 240×320 TFT via `LovyanGFX` + PSRAM double-buffered sprites):
  - Minimal Modern, Editorial Serif, Retro Nixie, Ultra-Dark Night, Orbital Horizon, Live Weather (pure-black animated weather via Open-Meteo), and Analog Chrono.
- **Ultra-Dark Display Dimming:** Combines `U400` 1-wire hardware backlight dimming (`GPIO 33`) with software RGB pixel scaling (`1–20%`), Deep Red Night Mode, and true hardware blackout (`0%`).
- **Ultrasonic Variable Warm Nightlight:** 11-bit gamma-corrected PWM at 19.5 kHz (`GPIO 19`) for silky-smooth dimming with zero speaker interference.
- **Alarm Clock & Audio Engine:** 48 kHz APLL `I2S0` → Nuvoton `NPCA110B` MaxxAudio DSP (`0x73`) → Heroic `HT8691R` Class-D amp (auto-muted via `PCA9555 P1.3` when idle), 3 synthesized wake-up chimes, configurable snooze (`1–30 min`) with live on-screen `ZZZ` countdown badge & cancel button, and configurable wake-up nightlight fade (`5s–5m`).
- **Local Web UI & Wireless OTA:** Served at `http://lofted.local` (with `Lofted-Clock` AP fallback) for live control, alarm/location management, and wireless OTA firmware updates.

## Build & Flash
```bash
# Serial flash (first time / recovery)
pio run -e lofted -t upload

# Wireless OTA flash
pio run -e lofted_ota -t upload
```

See [HARDWARE.md](HARDWARE.md) for the full reverse-engineered PCB pinout and [STATUS.md](STATUS.md) for current project progress.
