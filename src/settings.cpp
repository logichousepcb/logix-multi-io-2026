#include "settings.h"
#include "config.h"
#include <Preferences.h>

Settings settings;
static Preferences prefs;
static const char* NS = "logix";

void settingsLoad() {
  prefs.begin(NS, true);
  settings.wifiSsid = prefs.getString("wifi_ssid", "");
  settings.wifiPass = prefs.getString("wifi_pass", "");
  settings.i2cSda   = prefs.getUChar("i2c_sda", I2C_DEFAULT_SDA);
  settings.i2cScl   = prefs.getUChar("i2c_scl", I2C_DEFAULT_SCL);
  settings.i2cFreq  = prefs.getULong("i2c_freq", I2C_DEFAULT_FREQ);
  settings.oledEnabled = prefs.getBool("oled_on", true);
  settings.oledDriver  = prefs.getUChar("oled_drv", 0);
  settings.oledFlip    = prefs.getBool("oled_flip", false);
  prefs.end();
}

void settingsSaveWifi(const String& ssid, const String& pass) {
  prefs.begin(NS, false);
  prefs.putString("wifi_ssid", ssid);
  prefs.putString("wifi_pass", pass);
  prefs.end();
  settings.wifiSsid = ssid;
  settings.wifiPass = pass;
}

void settingsClearWifi() {
  prefs.begin(NS, false);
  prefs.remove("wifi_ssid");
  prefs.remove("wifi_pass");
  prefs.end();
  settings.wifiSsid = "";
  settings.wifiPass = "";
}

void settingsSaveI2c(uint8_t sda, uint8_t scl, uint32_t freq) {
  prefs.begin(NS, false);
  prefs.putUChar("i2c_sda", sda);
  prefs.putUChar("i2c_scl", scl);
  prefs.putULong("i2c_freq", freq);
  prefs.end();
  settings.i2cSda = sda;
  settings.i2cScl = scl;
  settings.i2cFreq = freq;
}

void settingsSaveDisplay(bool enabled, uint8_t driver, bool flip) {
  prefs.begin(NS, false);
  prefs.putBool("oled_on", enabled);
  prefs.putUChar("oled_drv", driver);
  prefs.putBool("oled_flip", flip);
  prefs.end();
  settings.oledEnabled = enabled;
  settings.oledDriver = driver;
  settings.oledFlip = flip;
}

void settingsFactoryReset() {
  prefs.begin(NS, false);
  prefs.clear();
  prefs.end();
  settingsLoad();
}
