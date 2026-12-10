#include "i2c_bus.h"
#include "settings.h"
#include "json_util.h"
#include "config.h"
#include "display.h"
#include <Wire.h>
#include <vector>

namespace {

struct Found {
  uint8_t addr;
  const char* kind;   // machine readable: mcp23017 / oled / other
  const char* name;
  const char* desc;
};

std::vector<Found> g_found;
bool     g_sdaHigh = true, g_sclHigh = true;
uint32_t g_lastScanMs = 0;
uint32_t g_scanDurationMs = 0;
bool     g_busStarted = false;
uint32_t g_generation = 0;

// WT32-ETH01 pins that are safe for I2C (bidirectional, not used by ETH,
// not a boot strapping pin that a pull-up would break). GPIO12 is excluded:
// a pull-up on it at boot selects 1.8 V flash and the board will not boot.
const uint8_t kI2cPins[] = {2, 4, 5, 14, 15, 17, 32, 33};

bool pinAllowed(uint8_t p) {
  for (uint8_t a : kI2cPins) if (a == p) return true;
  return false;
}

void identify(uint8_t a, Found& f) {
  f.addr = a;
  f.kind = "other";
  f.name = "Unknown device";
  f.desc = "";
  if (a >= 0x20 && a <= 0x27) {
    f.kind = "mcp23017"; f.name = "MCP23017";
    f.desc = "16-bit I/O expander (address 0x20-0x27, A2..A0 strapping)";
  } else if (a == 0x3C || a == 0x3D) {
    f.kind = "oled"; f.name = "OLED display";
    f.desc = "SSD1306 / SH1106 128x64 or 128x32";
  } else if (a >= 0x38 && a <= 0x3F) {
    f.name = "PCF8574A"; f.desc = "8-bit I/O expander";
  } else if (a >= 0x48 && a <= 0x4B) {
    f.name = "ADC / temp sensor"; f.desc = "ADS1115 / ADS1015 / PCF8591 / TMP102 / LM75";
  } else if (a >= 0x50 && a <= 0x57) {
    f.name = "EEPROM"; f.desc = "24Cxx EEPROM (or DS3231 module EEPROM)";
  } else if (a == 0x68 || a == 0x69) {
    f.name = "RTC / IMU"; f.desc = "DS3231 / DS1307 RTC or MPU6050";
  } else if (a == 0x76 || a == 0x77) {
    f.name = "Environment sensor"; f.desc = "BME280 / BMP280 / BME680";
  } else if (a == 0x40) {
    f.name = "PWM / power monitor"; f.desc = "PCA9685 / INA219 / HTU21D";
  }
}

void startBus() {
  if (g_busStarted) Wire.end();
  // Check idle line levels before handing the pins to the I2C driver.
  pinMode(settings.i2cSda, INPUT);
  pinMode(settings.i2cScl, INPUT);
  delayMicroseconds(50);
  g_sdaHigh = digitalRead(settings.i2cSda);
  g_sclHigh = digitalRead(settings.i2cScl);
  g_busStarted = Wire.begin(settings.i2cSda, settings.i2cScl, settings.i2cFreq);
  Wire.setTimeOut(50);
  Serial.printf("[I2C] bus SDA=%u SCL=%u %lu Hz %s (SDA %s, SCL %s)\n", settings.i2cSda,
                settings.i2cScl, (unsigned long)settings.i2cFreq, g_busStarted ? "ok" : "FAILED",
                g_sdaHigh ? "high" : "LOW", g_sclHigh ? "high" : "LOW");
}

void scan() {
  g_found.clear();
  uint32_t t0 = millis();
  if (g_busStarted && g_sdaHigh && g_sclHigh) {
    for (uint8_t a = 0x08; a <= 0x77; a++) {
      Wire.beginTransmission(a);
      if (Wire.endTransmission() == 0) {
        Found f;
        identify(a, f);
        g_found.push_back(f);
        Serial.printf("[I2C] 0x%02X %s\n", a, f.name);
      }
    }
  }
  g_scanDurationMs = millis() - t0;
  g_lastScanMs = millis();
  g_generation++;
  Serial.printf("[I2C] scan done: %u device(s)\n", (unsigned)g_found.size());
}

String pinsArray() {
  String s = "[";
  for (size_t i = 0; i < sizeof(kI2cPins); i++) {
    if (i) s += ',';
    s += kI2cPins[i];
  }
  return s + "]";
}

}  // namespace

namespace I2CBus {

void begin() {
  if (!pinAllowed(settings.i2cSda) || !pinAllowed(settings.i2cScl) || settings.i2cSda == settings.i2cScl) {
    Serial.println("[I2C] saved pins invalid -> defaults");
    settingsSaveI2c(I2C_DEFAULT_SDA, I2C_DEFAULT_SCL, settings.i2cFreq);
  }
  startBus();
  scan();
}

String scanJson(bool rescan) {
  if (rescan) { startBus(); scan(); }
  String devs = "[";
  for (size_t i = 0; i < g_found.size(); i++) {
    const Found& f = g_found[i];
    char hex[6];
    snprintf(hex, sizeof(hex), "0x%02X", f.addr);
    JsonObj o;
    o.num("addr", f.addr).str("hex", hex).str("kind", f.kind).str("name", f.name).str("desc", f.desc);
    if (i) devs += ',';
    devs += o.end();
  }
  devs += "]";

  String error;
  if (!g_busStarted) error = "I2C driver failed to start on these pins";
  else if (!g_sdaHigh || !g_sclHigh)
    error = String("Bus line held LOW (") + (!g_sdaHigh ? "SDA " : "") + (!g_sclHigh ? "SCL " : "") +
            ") - check wiring and pull-up resistors";

  JsonObj o;
  o.num("sda", settings.i2cSda).num("scl", settings.i2cScl).num("frequency", settings.i2cFreq)
   .boolean("sdaHigh", g_sdaHigh).boolean("sclHigh", g_sclHigh)
   .str("busError", error).num("scanMs", g_scanDurationMs)
   .num("ageMs", millis() - g_lastScanMs).num("count", g_found.size())
   .num("mcp23017", countKind("mcp23017")).num("oled", countKind("oled"))
   .raw("devices", devs);
  return o.end();
}

String configJson() {
  JsonObj o;
  o.num("sda", settings.i2cSda).num("scl", settings.i2cScl).num("frequency", settings.i2cFreq)
   .raw("pins", pinsArray());
  return o.end();
}

bool applyConfig(uint8_t sda, uint8_t scl, uint32_t freq, String& err) {
  if (!pinAllowed(sda) || !pinAllowed(scl)) { err = "Pin not allowed for I2C on WT32-ETH01"; return false; }
  if (sda == scl) { err = "SDA and SCL must be different pins"; return false; }
  for (uint8_t p : {sda, scl})
    if (Display::usesPin(p)) { err = String("GPIO") + p + " is used by the SPI display"; return false; }
  if (freq != 100000 && freq != 400000 && freq != 50000) { err = "Unsupported bus speed"; return false; }
  settingsSaveI2c(sda, scl, freq);
  startBus();
  scan();
  return true;
}

int countKind(const char* kind) {
  int n = 0;
  for (auto& f : g_found) if (strcmp(f.kind, kind) == 0) n++;
  return n;
}

bool present(uint8_t addr) {
  for (auto& f : g_found) if (f.addr == addr) return true;
  return false;
}

uint8_t oledAddr() {
  for (auto& f : g_found) if (strcmp(f.kind, "oled") == 0) return f.addr;
  return 0;
}

uint32_t generation() { return g_generation; }

}  // namespace I2CBus
