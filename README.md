# Logix Multi IO 2026 – scratch built firmware

Firmware for the **WT32-ETH01** (ESP32 + LAN8720 Ethernet), built with PlatformIO
(pioarduino platform 55.03.311, Arduino core 3.3.x). External libraries (fetched automatically by
PlatformIO): [U8g2](https://github.com/olikraus/u8g2) for OLEDs and Adafruit GFX / ST7735 and ST7789
for SPI TFTs.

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
| Expander Config | Tab per MCP23017 (green = detected, red = missing), pin type and name per GPIO, live states, JSON backup / restore |
| I2C | Bus scan (MCP23017, OLED and other common devices) |
| Display Config | Display type (I2C OLED or SPI TFT), rotation, colour inversion, SPI pins |
| MQTT | Broker settings, Home Assistant discovery, connection status, topic list |
| Connections | Ethernet / WiFi / AP status, WiFi scan + credentials, forget WiFi |
| Device Info | ESP32 chip, memory, firmware and MAC info, web firmware update, restart, factory reset |

## I2C

Default pins: **SDA = GPIO33 (485_EN), SCL = GPIO32 (CFG)**, 100 kHz. They can be changed on
the GPIO Config tab (only pins that are safe on the WT32-ETH01 are offered; GPIO12 is excluded because a
pull-up there stops the board from booting). Devices are identified by address only, so a scan does
not write to anything on the bus. The scan also reports if SDA or SCL is held low (missing pull-ups or
a wiring fault).

## MCP23017 expanders

Each MCP23017 (0x20-0x27) found on the I2C bus gets its own tab on the Expander Config page and is
remembered from then on. The tab label is green while the expander is detected and red when it is
missing; its settings are kept until you reconnect it or press "Forget". Every GPIO (pins 0-7 =
GPA0-7, 8-15 = GPB0-7) has a friendly name (up to 32 characters; default `<MAC suffix>0<address>-<port><bit>`,
e.g. `7B00020-A5`) and a type:

| Type | Direction |
|---|---|
| Output, Relay | Output (state kept across I2C rescans) |
| Binary, Door, Window, Switch | Input with pull-up |
| iBinary | Input with pull-up, inverted |
| Inactive | Unused (pulled-up input) |

## Status display

Supported displays (chosen on the Display Config tab):

| Type | Bus | Resolution |
|---|---|---|
| SSD1306 0.96" / SH1106 1.3" OLED | I2C (auto-detected at 0x3C/0x3D) | 128x64 |
| ST7735 1.44" / 1.8" (black or green tab) / 0.96" | SPI | 128x128, 128x160, 80x160 |
| ST7789 1.14" / 1.3"-1.54" / 1.69" / 1.9" / 2.0"-2.4" | SPI | 135x240, 240x240, 240x280, 170x320, 240x320 |

SPI TFT default pins (from `PINOUT.md`): **CS 5, DC 4, RST 2, MOSI 17, SCLK 33**. They can be
changed on the Display Config tab. SCLK 33 is also the default I2C SDA pin, so move I2C to other
pins (GPIO Config tab) before using a TFT.

The display shows a status screen:
header with Ethernet / WiFi icons and an "AP" badge, the active IP address, a status line
("BOOTING...", "Checking Ethernet..", "WiFi connecting...", "AP ACTIVE", "Online"),
the hostname (or AP SSID in AP mode) and uptime (days, hours, minutes, seconds).
It also shows "RESTARTING..." and "UPDATING..." messages.

## MQTT

Set the broker on the **MQTT** tab (host, port, optional user name / password). Topics, with
`<base>` = `logix/<hostname>` unless changed:

| Topic | Payload |
|---|---|
| `<base>/status` | `online` / `offline` (retained, last will) |
| `<base>/<pin id>/state` | `ON` / `OFF` (retained), sent on every change, e.g. `logix/logix-multiio-7b00/x20_a0/state` |
| `<base>/<pin id>/set` | outputs and relays only: `ON`, `OFF` or `TOGGLE` |

Inputs read `ON` when the pin is high (open contact, internal pull-up), `iBinary` inverts that.
With Home Assistant discovery on, every active pin appears automatically under one device:
inputs as binary sensors (door / window device class), outputs and relays as switches. The
connection is plain MQTT (no TLS).

## Home Assistant (LogixDIY integration)

The board is the **Logix MultiIO** (model `logixmultiio`) in the
[LogixDIY](https://github.com/logichousepcb/LogixDIY) Home Assistant integration. It is found
automatically (mDNS `_logix._tcp`, or the retained MQTT message `logix/discovery/<id>`) or added by
IP / host name; identity is served at `GET /api/info`. Input pins become binary sensors, Output and
Relay pins switches. When using the integration, turn **MQTT discovery** off on the MQTT tab, or
every pin appears twice in Home Assistant.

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
| `src/display.*` | Status display (I2C OLED / SPI TFT) |
| `src/expanders.*` | MCP23017 expanders: remembered tabs, pin types, register setup, input polling |
| `src/mqtt.*` | MQTT client: pin states, output commands, Home Assistant discovery |
| `src/device_info.*` | ESP32 chip / memory / firmware information |
| `src/settings.*` | Saved settings (NVS / Preferences) |
| `src/web.*` | HTTP server, REST API v1, firmware upload |
| `docs/openapi.yaml` | API description (embedded into the firmware by `scripts/embed_openapi.py`) |
| `src/web_ui.h`, `src/web_setup.h` | Embedded web pages |

## REST API

All configuration and I/O is available over a JSON REST API at `http://<device>/api/v1`; the web UI
uses the same API. The API is described in [`docs/openapi.yaml`](docs/openapi.yaml) (OpenAPI 3.0).
The device serves the spec at `/api/v1/openapi.yaml` and a browsable viewer at `/api/docs` (the viewer
loads Swagger UI from the internet).

| Area | Endpoints |
|---|---|
| Status / system | `GET /status`, `GET /system`, `POST /system/restart`, `POST /system/factory-reset`, `POST /system/firmware` |
| Network | `GET /network`, `GET /network/wifi/scan`, `PUT /network/wifi`, `DELETE /network/wifi` |
| I2C | `GET /i2c`, `POST /i2c/scan`, `GET` / `PUT /i2c/config` |
| Display | `GET` / `PUT /display` |
| Expanders | `GET /expanders`, `GET` / `PUT /expanders/config` (backup / restore), `GET` / `PATCH` / `DELETE /expanders/{address}`, `GET` / `PATCH /expanders/{address}/pins/{pin}` |
| MQTT | `GET` / `PUT /mqtt`, `POST /mqtt/republish` |
| I/O | `GET /io` (all active pins with name, type and state) |

Examples:

```bash
# name and type a pin
curl -X PATCH http://logix-multiio-7b00.local/api/v1/expanders/0x20/pins/0      -H "Content-Type: application/json" -d '{"name": "GarageD", "type": "door"}'

# switch a relay output on
curl -X PATCH http://logix-multiio-7b00.local/api/v1/expanders/0x20/pins/8      -H "Content-Type: application/json" -d '{"state": true}'
```

Each expander pin has a stable `id` such as `x20_a5` (expander 0x20, GPA5) that does not change when
the pin is renamed; it is meant for MQTT topics. Errors return a 4xx/5xx status with `{"error": "..."}`.
The API has no authentication, so keep the device on a trusted network.

## License

[MIT](LICENSE)
