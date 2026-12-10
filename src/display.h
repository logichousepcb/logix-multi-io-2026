#pragma once
#include <Arduino.h>
#include "settings.h"

// Status display: 128x64 I2C OLED (SSD1306 / SH1106, auto-detected at 0x3C/0x3D)
// or an SPI colour TFT (ST7735 / ST7789, pins from settings / PINOUT.md).
//
//   +-----------------------------+
//   | LOGIX            [AP][W][E] |  header: AP badge, WiFi / Ethernet icons
//   | 192.168.1.50                |  active IP address (last input change for 10 s)
//   | Online / AP ACTIVE / ...    |  status message
//   | logix-multiio-7b00.local    |  hostname (or AP SSID in AP mode)
//   | Up 0d 03h 14m 05s           |  uptime
//   +-----------------------------+

namespace Display {
void   begin();                                    // init + "BOOTING" splash (call after I2CBus::begin)
void   loop();                                     // refreshes once per second, re-inits after I2C rescans
void   message(const char* text, uint32_t ms = 0); // full-screen message, drawn immediately (0 = until cleared)
void   inputEvent(const String& text);             // shown on the IP line for 10 s (a newer event replaces it)
bool   present();                                  // a display is being driven
bool   usesPin(uint8_t pin);                       // pin claimed by the configured SPI display
String json();                                     // types, settings and state for the web UI
bool   applyConfig(const DisplayConfig& cfg, String& err);
}
