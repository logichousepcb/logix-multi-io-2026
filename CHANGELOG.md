# Changelog

All notable changes to this firmware are recorded here.
The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/) and the project uses
[semantic versioning](https://semver.org).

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
