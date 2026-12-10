#pragma once
#include <Arduino.h>

// Status display (I2C OLED or SPI TFT). Types are listed in display.cpp.
struct DisplayConfig {
  bool    enabled;
  uint8_t type;      // index into the display type table (0 = SSD1306, 1 = SH1106, 2+ = SPI TFTs)
  uint8_t rotation;  // 0..3 = 0/90/180/270 degrees (OLEDs: 0 or 2)
  bool    invert;    // invert TFT colours (panel dependent)
  uint8_t cs, dc, rst, mosi, sclk;  // SPI TFT pins, rst = 255 for none
};

// Persistent settings stored in NVS (Preferences).
struct Settings {
  String   wifiSsid;
  String   wifiPass;
  uint8_t  i2cSda;
  uint8_t  i2cScl;
  uint32_t i2cFreq;
  DisplayConfig disp;
};

extern Settings settings;

void settingsLoad();
void settingsSaveWifi(const String& ssid, const String& pass);
void settingsClearWifi();
void settingsSaveI2c(uint8_t sda, uint8_t scl, uint32_t freq);
void settingsSaveDisplay(const DisplayConfig& d);
void settingsFactoryReset();
