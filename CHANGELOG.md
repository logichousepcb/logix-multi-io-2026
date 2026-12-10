# Changelog

All notable changes to this firmware are recorded here.
The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/) and the project uses
[semantic versioning](https://semver.org).

## [0.9.0] - 2026-12-10

### Added
- Logix device family support for the LogixDIY Home Assistant integration (model
  `logixmultiio`, "Logix MultiIO"): `GET /api/info`, the `_logix._tcp` mDNS service and, with
  MQTT on, the retained discovery message `logix/discovery/<id>`.
- `rssi` in `GET /api/v1/status` (WiFi signal in dBm, null on Ethernet).

## [0.8.0] - 2026-12-10

### Added
- MQTT client with its own **MQTT** tab in the web UI: broker host / port, user name and
  password, client id, base topic, live connection status and a table of every topic.
- Topics: `<base>/status` (online / offline, retained, last will), `<base>/<pin id>/state`
  (`ON` / `OFF`, retained, sent on every change) and `<base>/<pin id>/set` for outputs and
  relays (`ON`, `OFF`, `TOGGLE`). The base topic defaults to `logix/<hostname>`.
- Home Assistant MQTT discovery (on by default): inputs appear as binary sensors (door /
  window device class), outputs and relays as switches, all under one device. Renaming or
  retyping a pin updates Home Assistant; inactive pins are removed. Re-announces when Home
  Assistant restarts.
- API: `GET` / `PUT /api/v1/mqtt`, `POST /api/v1/mqtt/republish`.

## [0.7.0] - 2026-12-10

### Added
- Expander input pins are polled every 50 ms and changes are reported (serial log
  `[EXP] input ...`, and an internal callback for upcoming MQTT support).
- Display: the last input change (`<name> ON/OFF`) replaces the IP address line for
  10 seconds, highlighted; a newer change replaces it and restarts the 10 seconds.

### Changed
- Ethernet diagnostics: the GPIO0 clock sample is now informational only (a running
  50 MHz clock can read as a constant level once the EMAC owns the pin), so it no longer
  produces a false "No 50 MHz clock" verdict.

## [0.6.0] - 2026-12-10

### Added
- Expander config backup & restore: **Save expander config** downloads the pin types and
  names of every expander as a JSON file; **Load expander config** restores it (validated
  all-or-nothing, connected expanders are reconfigured immediately).
- API: `GET /api/v1/expanders/config` (backup) and `PUT /api/v1/expanders/config` (restore).

## [0.5.0] - 2026-12-09

### Added
- Friendly name per expander GPIO (up to 32 characters). Unnamed pins use the default
  `<MAC suffix>0<address>-<port><bit>`, e.g. `7B00020-A5`.
- Stable pin ids (`x20_a5`) for MQTT topics / integrations.
- REST API v1 under `/api/v1` (JSON in and out), documented in `docs/openapi.yaml`
  (OpenAPI 3.0). The spec is built into the firmware: `/api/v1/openapi.yaml`, with a
  browsable viewer at `/api/docs`.
- `GET /api/v1/io`: flat list of all active I/O points.
- Ethernet diagnostics: logged when Ethernet gets no link, and available as
  `GET /api/v1/network/ethernet/diagnostics` and `POST /api/v1/network/ethernet/link-test`.

### Changed
- **Breaking:** the old `/api/*` endpoints are replaced by `/api/v1/*` (the web UI uses the new API).
  Errors are now `{"error": "..."}` with a 4xx/5xx status.
- I2C responses use `frequency` (was `freq`) and `busError` (was `error`); the display response
  uses `inactiveReason` (was `error`).

## [0.4.0] - 2026-12-09

### Added
- Expander Config: a tab per MCP23017, labelled with its address (green = detected,
  red = not detected). Expanders are remembered once found, with their settings.
- Pin type per expander GPIO: iBinary, Binary, Output, Door, Window, Switch, Relay, Inactive.
  Output and Relay drive the pin; all others are pulled-up inputs (iBinary reads inverted).
- Live pin states and output on/off buttons on the expander tabs.
- API: `GET /api/expanders`, `POST /api/expanders/pins` (addr, pins), `/api/expanders/output`
  (addr, pin, on), `/api/expanders/forget` (addr).

## [0.3.0] - 2026-12-09

### Added
- SPI colour TFT status displays: ST7735 (1.44" 128x128, 1.8" 128x160 black/green tab,
  0.96" 80x160) and ST7789 (1.14" 135x240, 1.3"/1.54" 240x240, 1.69" 240x280, 1.9" 170x320,
  2.0"/2.4" 240x320), with rotation and colour-inversion options.
- Configurable SPI pins on Display Config, defaulting to the board pinout
  (CS 5, DC 4, RST 2, MOSI 17, SCLK 33). Pins shared with I2C are refused.

### Changed
- `/api/display` now takes `type`, `rotation`, `invert`, `cs`, `dc`, `rst`, `mosi`, `sclk`.

## [0.2.0] - 2026-12-09

### Added
- OLED status screen (SSD1306 / SH1106, 128x64): IP address, boot / network / AP messages,
  Ethernet and WiFi icons, uptime in days, hours, minutes and seconds.
- Display Config settings: enable/disable, controller type, 180° rotation (`/api/display`).
- I2C SDA/SCL/speed settings on the GPIO Config page.
- Git revision stamped into the firmware and shown on Device Info.

### Changed
- Default serial upload speed lowered to 115200 baud (460800 was unreliable).

## [0.1.0] - 2026-12-08

### Added
- Initial firmware for the WT32-ETH01: Ethernet → WiFi → setup AP with captive portal, mDNS,
  tabbed web UI, I2C bus scan, device info, web firmware update.
