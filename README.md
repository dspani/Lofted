# Lofted

Custom standalone C++ firmware for the **Loftie Alarm Clock** (`ESP32-WROVER-B MFN16R8`, 16 MB Flash, 8 MB PSRAM) — 100% local, zero cloud.

## Features
- **7 Switchable Clock Faces** (`ST7789` 240×320 TFT via `LovyanGFX` + PSRAM double-buffered sprites):
  - Minimal Modern, Editorial Serif, Retro Nixie, Ultra-Dark Night, Orbital Horizon, Live Weather (pure-black animated weather via Open-Meteo), and Analog Chrono.
- **Ultra-Dark Display Dimming:** Combines `U400` 1-wire hardware backlight dimming (`GPIO 33`) with software RGB pixel scaling (`1–20%`), Deep Red Night Mode, and true hardware blackout (`0%`).
- **Ultrasonic Variable Warm Nightlight:** 11-bit gamma-corrected PWM at 19.5 kHz (`GPIO 19`) for silky-smooth dimming with zero speaker interference.
- **Alarm Clock & Audio Engine:** 48 kHz APLL `I2S0` → Nuvoton `NPCA110B` MaxxAudio DSP (`0x73`) → Heroic `HT8691R` Class-D amp (auto-muted via `PCA9555 P1.3` when idle), 3 synthesized wake-up chimes, configurable snooze (`1–30 min`) with live on-screen `ZZZ` countdown badge & cancel button, and configurable wake-up nightlight fade (`5s–5m`).
- **Local Web UI & Wireless OTA:** Served at `http://lofted.local` (with `Lofted-Clock` AP fallback) for live control, alarm/location management, and wireless OTA firmware updates.
- **AirPlay 1 Wireless Speaker:** Standalone RAOP receiver (`Lofted` in the AirPlay picker) with a bit-exact ALAC decoder, hardware volume control, and a Now Playing screen with album art, title, artist, and progress.

## Setup

1. Install [PlatformIO](https://platformio.org/).
2. Fetch the public AirPort Express RSA key required for AirPlay 1 (downloaded from the [shairplay](https://github.com/juhovh/shairplay) project; not committed to this repo):
   ```bash
   ./scripts/fetch_airport_key.sh
   ```
3. *(Recommended)* Set passwords via environment variables before building. They are compiled into the firmware and never stored in the repo:
   ```bash
   export LOFTED_OTA_PASSWORD='choose-a-strong-password'   # ArduinoOTA + Web UI firmware/Wi-Fi endpoints (user: lofted)
   export LOFTED_AP_PASSWORD='at-least-8-chars'            # WPA2 password for the Lofted-Clock setup AP
   ```
   If unset, OTA updates and the setup AP are **unauthenticated** — anyone on your network (or in range of the setup AP) could flash firmware.

## Build & Flash
```bash
# Serial flash (first time / recovery) — adjust upload_port in platformio.ini for your adapter
pio run -e lofted -t upload

# Wireless OTA flash (uses LOFTED_OTA_PASSWORD if set)
pio run -e lofted_ota -t upload
```

On first boot (or if Wi-Fi fails), join the `Lofted-Clock` access point and open `http://192.168.4.1` to enter your Wi-Fi credentials and timezone.

## Notes & Disclaimer
- `include/npca110b_blobs.h` contains audio DSP configuration data extracted from the stock Loftie firmware for interoperability. Loftie is a trademark of its respective owner; this project is unofficial and not affiliated with or endorsed by Loftie.
- Flashing custom firmware may void your warranty. Back up your stock flash first (`esptool.py read_flash 0 0x1000000 backup.bin`).

See [HARDWARE.md](HARDWARE.md) for the full reverse-engineered PCB pinout and [STATUS.md](STATUS.md) for current project progress.

## License
Released under the [MIT License](LICENSE).
