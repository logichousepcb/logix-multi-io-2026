// ---------------------------------------------------------------------------
// Logix Multi IO 2026 - scratch built firmware
// Board: WT32-ETH01 (ESP32 + LAN8720)
//
// Boot: Ethernet -> WiFi (saved credentials) -> setup AP with captive portal.
// Web UI on port 80, also reachable as http://logix-multiio-xxxx.local
// ---------------------------------------------------------------------------
#include <Arduino.h>
#include "config.h"
#include "settings.h"
#include "net_manager.h"
#include "i2c_bus.h"
#include "web.h"
#include "display.h"

void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.printf("\n\n=== %s v%s ===\n", FW_NAME, FW_VERSION);
  Serial.printf("[SYS] %s rev %d, %u MHz, flash %u MB\n", ESP.getChipModel(), ESP.getChipRevision(),
                ESP.getCpuFreqMHz(), ESP.getFlashChipSize() / (1024 * 1024));

  settingsLoad();
  I2CBus::begin();
  Display::begin();   // "BOOTING..." splash
  Net::begin();
  Web::begin();
}

void loop() {
  Net::loop();
  Web::loop();
  Display::loop();
  delay(2);
}
