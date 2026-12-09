#pragma once
#include <Arduino.h>

// Persistent settings stored in NVS (Preferences).
struct Settings {
  String   wifiSsid;
  String   wifiPass;
  uint8_t  i2cSda;
  uint8_t  i2cScl;
  uint32_t i2cFreq;
  bool     oledEnabled;
  uint8_t  oledDriver;   // 0 = SSD1306, 1 = SH1106
  bool     oledFlip;     // rotate 180 degrees
};

extern Settings settings;

void settingsLoad();
void settingsSaveWifi(const String& ssid, const String& pass);
void settingsClearWifi();
void settingsSaveI2c(uint8_t sda, uint8_t scl, uint32_t freq);
void settingsSaveDisplay(bool enabled, uint8_t driver, bool flip);
void settingsFactoryReset();
