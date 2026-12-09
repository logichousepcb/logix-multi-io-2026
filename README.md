# Logix Multi IO 2026 – scratch built firmware

Firmware for the **WT32-ETH01** (ESP32 + LAN8720 Ethernet), built with PlatformIO
(pioarduino platform 55.03.311, Arduino core 3.3.x). The only external library is
[U8g2](https://github.com/olikraus/u8g2) for the OLED, fetched automatically by PlatformIO.

## Build / flash

```bash
pio run                      # build
pio run -t upload            # flash (USB-serial adapter; IO0 -> GND while resetting)
pio device monitor           # serial log, 115200 baud
```

WT32-ETH01 flashing: connect a 3.3 V USB-serial adapter to TX0 (GPIO1) / RX0 (GPIO3) / GND / 5V,
tie **IO0 to GND**, power-cycle, upload, then remove the IO0 jumper and power-cycle again.
After the first flash, later updates can be uploaded from **Device Info → Firmware update**
(`.pio/build/wt32-eth01/firmware.bin`).

## Network start-up

1. **Ethernet** – waits up to 5 s for a cable link, then up to 15 s for a DHCP address.
2. **WiFi** – if Ethernet is missing, connects with the saved credentials (20 s timeout).
3. **Setup AP** – if no credentials are saved (or WiFi fails), it starts an access point
   `Logix-MultiIO-XXXX` (password `logix1234`, set in `src/config.h`) with a captive portal at
   `http://192.168.4.1/setup`. With saved credentials it keeps retrying WiFi in the background
   (only while no one is connected to the AP).

Ethernet always wins: if a cable is plugged in later and gets an address, WiFi and the AP are shut down.
If Ethernet is lost, the device falls back to WiFi / AP.

The device is also reachable as `http://logix-multiio-xxxx.local` (mDNS). `xxxx` is the last
two bytes of the MAC address, printed on the serial log at boot.

## Web UI tabs

| Tab | Status |
|---|---|
| Main | Network / system / I2C overview, I/O placeholder |
| GPIO Config | I2C SDA/SCL/speed settings, WT32-ETH01 pin reference |
| Expander Config | Lists detected MCP23017s (with A2..A0 address bits), config placeholder |
| I2C | Bus scan (MCP23017, OLED and other common devices) |
| Display Config | Detected OLED, enable/disable, SSD1306/SH1106 controller, 180° rotation |
| Connections | Ethernet / WiFi / AP status, WiFi scan + credentials, forget WiFi |
| Device Info | ESP32 chip, memory, firmware and MAC info, web firmware update, restart, factory reset |

## I2C

Default pins: **SDA = GPIO33 (485_EN), SCL = GPIO32 (CFG)**, 100 kHz. They can be changed on
the GPIO Config tab (only pins that are safe on the WT32-ETH01 are offered; GPIO12 is excluded because a
pull-up there stops the board from booting). Devices are identified by address only, so a scan does
not write to anything on the bus. The scan also reports if SDA or SCL is held low (missing pull-ups or
a wiring fault).

## OLED status screen

A 128x64 SSD1306 or SH1106 OLED at 0x3C/0x3D is used automatically as a status screen:
header with Ethernet / WiFi icons and an "AP" badge, the active IP address, a status line
("BOOTING...", "Checking Ethernet..", "WiFi connecting...", "AP ACTIVE", "Online"),
the hostname (or AP SSID in AP mode) and uptime (days, hours, minutes, seconds).
It also shows "RESTARTING..." and "UPDATING..." messages.

## Versioning

The firmware uses [semantic versioning](https://semver.org). The version is `FW_VERSION` in
`src/config.h`; `scripts/version.py` adds the git revision (`git describe`) at build time.
Both are shown on the Device Info tab.

To release: bump `FW_VERSION`, add an entry to `CHANGELOG.md`, commit, then
`git tag vX.Y.Z && git push --follow-tags`.

## Source layout

| File | Purpose |
|---|---|
| `src/config.h` | Pins, timeouts, AP name/password, version |
| `src/main.cpp` | Start-up and main loop |
| `src/net_manager.*` | Ethernet → WiFi → AP state machine, captive DNS, mDNS |
| `src/i2c_bus.*` | I2C bus start-up, scanning and device identification |
| `src/display.*` | OLED status screen |
| `src/device_info.*` | ESP32 chip / memory / firmware information |
| `src/settings.*` | Saved settings (NVS / Preferences) |
| `src/web.*` | HTTP server, JSON API, firmware upload |
| `src/web_ui.h`, `src/web_setup.h` | Embedded web pages |

## JSON API

`GET /api/summary`, `/api/info`, `/api/net`, `/api/i2c`, `/api/i2c/config`, `/api/display`, `/api/wifi/scan`
`POST /api/i2c/scan`, `/api/i2c/config` (sda, scl, freq), `/api/display` (enabled, driver, flip), `/api/wifi` (ssid, pass),
`/api/wifi/forget`, `/api/restart`, `/api/factory-reset`, `/update` (multipart firmware)

## License

[MIT](LICENSE)
