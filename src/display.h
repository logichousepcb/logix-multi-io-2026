#pragma once
#include <Arduino.h>

// 128x64 I2C OLED status screen (SSD1306 or SH1106, auto-detected at 0x3C/0x3D).
//
//   +-----------------------------+
//   | LOGIX            [AP][W][E] |  header: WiFi / Ethernet icons
//   | 192.168.1.50                |  active IP address
//   | Online / AP ACTIVE / ...    |  status message
//   | logix-multiio-7b00.local    |  hostname (or AP SSID in AP mode)
//   | Up 0d 03h 14m 05s           |  uptime
//   +-----------------------------+

namespace Display {
void   begin();                                   // init + "BOOTING" splash (call after I2CBus::begin)
void   loop();                                    // redraws once per second, re-inits after I2C rescans
void   message(const char* text, uint32_t ms = 0); // full-screen message, drawn immediately (0 = until cleared)
bool   present();                                 // an OLED is detected and driven
String json();                                    // settings + state for the web UI
bool   applyConfig(bool enabled, uint8_t driver, bool flip, String& err);
}
