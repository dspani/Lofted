# Loftie Alarm Clock (`Loftie_M11` / `HWType 10`) Hardware Pinout & Architecture

Extracted via PCB inspection (`Loftie_M11` 2023-11-16, `Loftie_P6` 2023-11-17), live stock boot log (`0010_2.4.3`), and static disassembly of `ota_0` (`backups/loftie_full_dump.bin`).

---

## 1. Core Module & Flash
- **MCU:** `ESP32-WROVER-B (MFN16R8)` — `ESP32-D0WD` rev 1.1, 40 MHz XTAL, **16 MB SPI Flash** (GigaDevice `c8:4018`, DIO @ 40 MHz), **8 MB PSRAM** (uses GPIO 16/17 internally).
- **Debug Header:** 5-pin 1.25mm Molex PicoBlade (`0151340500`) next to the SD card slot.
  - Looking at `Loftie_M11` with SD card on the **left**, pins left → right: `GND`, `RXD0`, `TXD0`, `EN`, `IO0`.
- **Golden Backup:** `backups/loftie_full_dump.bin` (16 MB, unencrypted, SHA-256 `e96c925edb6870dbc72fbd37db99b32f84644219b89e8f84cee9b4cb43ada7a0`).

---

## 2. Complete ESP32 GPIO Pinout

| GPIO | Peripheral | Signal / Function | Notes |
| :---: | :--- | :--- | :--- |
| **0** | Audio (`I2S0`) | `MCLK` (`CLK_OUT1`) | 12.288 MHz (256×48 kHz via APLL); also boot strap pin on PicoBlade |
| **1** | Debug UART0 | `TXD0` | PicoBlade header |
| **2** | Display (`SPI2`) | `SCLK` | ST7789 SPI clock (20 MHz, SPI Mode 2) |
| **3** | Debug UART0 | `RXD0` | PicoBlade header |
| **4** | Display (`ST7789`) | `RST` | Display hardware reset (output) |
| **5** | Display (`SPI2`) | `CS` | ST7789 chip select |
| **12** | Audio (`I2S0`) | `DOUT` | I2S serial data out → `NPCA110B` |
| **14** | SD Card (`SPI3`) | `SCLK` | SPI3 clock (20 MHz) |
| **15** | SD Card (`SPI3`) | `CS` | Driven low during init (`sdspi_host` uses `cs=-1`) |
| **18** | Display (`SPI2`) | `MOSI` | ST7789 SPI data |
| **19** | Warm Nightlight | `PWM` (`LEDC Ch 0`) | Dims 8 warm-white LEDs (`D102`–`D109`) on `Loftie_P6` |
| **22** | SD Card (`SPI3`) | `MOSI` | SPI3 MOSI |
| **23** | Display (`ST7789`) | `DC` | Display Data/Command select (output) |
| **25** | Audio (`I2S0`) | `BCLK` | I2S bit clock → `NPCA110B` |
| **26** | System `I2C0` | `SDA` | 100 kHz, internal pull-up enabled |
| **27** | System `I2C0` | `SCL` | 100 kHz, internal pull-up enabled |
| **32** | Audio (`I2S0`) | `WS` / `LRCLK` | I2S word select (48 kHz, 32-bit slots) |
| **33** | Display Backlight | `CTRL` (1-wire pulse) | Controls `U400` (`3332` 16-step 1-wire pulse-dimming LED boost IC) |
| **34** | SD Card (`SPI3`) | `MISO` | Input-only pin |
| **36** | Sensors (`ADC1_CH0`) | Ambient Light / Batt | 12-bit, `ADC_ATTEN_DB_6`, 64-sample average *(verify which is ALS vs Batt on bring-up)* |
| **39** | Sensors (`ADC1_CH3`) | Battery / Ambient Light | 12-bit, `ADC_ATTEN_DB_6`, 64-sample average *(verify which is ALS vs Batt on bring-up)* |

*(GPIOs 6–11 = internal SPI Flash; GPIOs 16–17 = internal PSRAM.)*

---

## 3. I2C Bus (`I2C_NUM_0`: `SDA = GPIO 26`, `SCL = GPIO 27`, 100 kHz)

| 7-bit Addr | IC / RefDes | Function | Key Details |
| :---: | :--- | :--- | :--- |
| **`0x20`** | `U200` (`PCA9555` / `TCA9555` 16-bit GPIO expander) | Top buttons & control lines | Config regs: `0x06 = 0x7B`, `0x07 = 0x57`. **4 top buttons** (`Snooze`, `Left`, `Right`, `PWR`) are **Port 0 bits 3–6** (`mask 0x78`, active-low). **Port 0 bit 2 (`0x04`)** toggles SD card power/reset. |
| **`0x51`** | `U201` area (8-pin SOIC + `Y202` 32.768 kHz XTAL) | External RTC (`PCF8563` / `BM8563`) | Battery-backed timekeeping across reboots/power loss. |
| **`0x73`** | Nuvoton `NPCA110B` | Audio DSP / I2S DAC | MaxxAudio-3 Lite DSP feeding `U300` (**Heroic `HT8691R`** mono Class-D amp). Stock firmware uploads DSP/EQ config blobs from `ota_0` DROM (`0x3f40e35c` / `0x3f40e4d0`) over I2C before playback. |

---

## 4. Peripheral Implementation Notes for HomeSpan

1. **Front Display (`ST7789`):**
   - Resolution: `240 × 320`, `PORTRAIT_INVERTED` (`MADCTL 0x36 = 0x00`), SPI2 @ 20 MHz, **SPI Mode 2** (`CPOL=1, CPHA=0`).
   - **Backlight (`GPIO 33`):** Driven by a 1-wire pulse-counting LED boost IC (`U400`). Stock brightness levels `0..12` map to pulse counts: `[16, 15, 14, 13, 12, 10, 9, 8, 6, 5, 4, 2, 1]` (1 pulse = max brightness, 16 = dimmest; pull low for >3 ms to turn off / blackout mode).
2. **Warm Nightlight (`GPIO 19`):**
   - Standard ESP32 `LEDC` PWM (Channel 0) driving the 8 warm-white LEDs (`D102`–`D109`) on `Loftie_P6`. Directly maps to HomeSpan `Service::LightBulb` with `Characteristic::Brightness`.
3. **Top Buttons (`PCA9555` @ `0x20`):**
   - Poll Port 0 (`reg 0x00`), mask `0x78` (bits 3, 4, 5, 6), active-low. Maps cleanly to 4× HomeSpan `Service::StatelessProgrammableSwitch`.
4. **Internal SD Card (`SPI3`):**
   - 16 GB SDHC formatted with **LittleFS** (not FAT32) containing stock alarm/sound MP3s under `/sdcard/alarms/...`.
5. **Audio (`I2S0` + `NPCA110B` @ `0x73` + `HT8691R`):**
   - 48 kHz, 32-bit slots, APLL enabled, `MCLK = GPIO 0`, `BCLK = GPIO 25`, `WS = GPIO 32`, `DOUT = GPIO 12`.
   - Must initialize `NPCA110B` over I2C (`0x73`) before audio will pass to the `HT8691R` speaker amp.
