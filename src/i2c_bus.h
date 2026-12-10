#pragma once
#include <Arduino.h>

// I2C bus handling and device discovery.
// Device identification is by address only (no register writes are made
// during a scan, so nothing attached to the bus is disturbed).

namespace I2CBus {
void   begin();                 // start bus with saved pins and run first scan
String scanJson(bool rescan);   // JSON with bus info + detected devices
String configJson();            // pins/frequency + selectable pins
bool   applyConfig(uint8_t sda, uint8_t scl, uint32_t freq, String& err);
int    countKind(const char* kind);  // from last scan: "mcp23017", "oled", ...
bool    present(uint8_t addr);     // address answered the last scan
uint8_t oledAddr();             // 0x3C/0x3D from last scan, 0 if none
uint32_t generation();          // bumps every time the bus is restarted + rescanned
}
