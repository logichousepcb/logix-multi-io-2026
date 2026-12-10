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
  DisplayConfig& d = settings.disp;
  d.enabled  = prefs.getBool("oled_on", true);
  d.type     = prefs.getUChar("oled_drv", 0);
  d.rotation = prefs.getUChar("disp_rot", prefs.getBool("oled_flip", false) ? 2 : 0);
  d.invert   = prefs.getBool("disp_inv", false);
  d.cs       = prefs.getUChar("tft_cs", TFT_DEFAULT_CS);
  d.dc       = prefs.getUChar("tft_dc", TFT_DEFAULT_DC);
  d.rst      = prefs.getUChar("tft_rst", TFT_DEFAULT_RST);
  d.mosi     = prefs.getUChar("tft_mosi", TFT_DEFAULT_MOSI);
  d.sclk     = prefs.getUChar("tft_sclk", TFT_DEFAULT_SCLK);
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

void settingsSaveDisplay(const DisplayConfig& d) {
  prefs.begin(NS, false);
  prefs.putBool("oled_on", d.enabled);
  prefs.putUChar("oled_drv", d.type);
  prefs.putUChar("disp_rot", d.rotation);
  prefs.remove("oled_flip");
  prefs.putBool("disp_inv", d.invert);
  prefs.putUChar("tft_cs", d.cs);
  prefs.putUChar("tft_dc", d.dc);
  prefs.putUChar("tft_rst", d.rst);
  prefs.putUChar("tft_mosi", d.mosi);
  prefs.putUChar("tft_sclk", d.sclk);
  prefs.end();
  settings.disp = d;
}

void settingsFactoryReset() {
  prefs.begin(NS, false);
  prefs.clear();
  prefs.end();
  prefs.begin("logix_exp", false);   // remembered expanders + pin types
  prefs.clear();
  prefs.end();
  prefs.begin("logix_mqtt", false);  // MQTT broker settings
  prefs.clear();
  prefs.end();
  settingsLoad();
}
