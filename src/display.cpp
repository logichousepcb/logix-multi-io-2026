#include "display.h"
#include "config.h"
#include "settings.h"
#include "i2c_bus.h"
#include "net_manager.h"
#include "json_util.h"
#include <U8g2lib.h>
#include <SPI.h>
#include <Adafruit_ST7735.h>
#include <Adafruit_ST7789.h>
#include <WiFi.h>

namespace {

// ---- display type table -------------------------------------------------------
enum Ctrl : uint8_t { C_SSD1306, C_SH1106, C_ST7735, C_ST7789 };

struct DispType {
  const char* name;
  Ctrl     ctrl;
  uint16_t w, h;    // native (rotation 0) resolution
  uint8_t  tab;     // ST7735 initR() variant
};

// The index is what gets saved: only append new types.
const DispType kTypes[] = {
  {"SSD1306 OLED 0.96\" 128x64 (I2C)",     C_SSD1306, 128, 64, 0},
  {"SH1106 OLED 1.3\" 128x64 (I2C)",       C_SH1106,  128, 64, 0},
  {"ST7735 1.44\" 128x128 (SPI)",          C_ST7735,  128, 128, INITR_144GREENTAB},
  {"ST7735 1.8\" 128x160 black tab (SPI)", C_ST7735,  128, 160, INITR_BLACKTAB},
  {"ST7735 1.8\" 128x160 green tab (SPI)", C_ST7735,  128, 160, INITR_GREENTAB},
  {"ST7735 0.96\" 80x160 (SPI)",           C_ST7735,  80, 160, INITR_MINI160x80},
  {"ST7789 1.14\" 135x240 (SPI)",          C_ST7789,  135, 240, 0},
  {"ST7789 1.3\"/1.54\" 240x240 (SPI)",    C_ST7789,  240, 240, 0},
  {"ST7789 1.69\" 240x280 (SPI)",          C_ST7789,  240, 280, 0},
  {"ST7789 1.9\" 170x320 (SPI)",           C_ST7789,  170, 320, 0},
  {"ST7789 2.0\"/2.4\" 240x320 (SPI)",     C_ST7789,  240, 320, 0},
};
const uint8_t kTypeCount = sizeof(kTypes) / sizeof(kTypes[0]);

// Output-capable WT32-ETH01 pins not used by Ethernet (GPIO12 excluded: boot strapping / relay).
const uint8_t kSpiPins[] = {2, 4, 5, 14, 15, 17, 32, 33};
const uint8_t PIN_NONE = 255;

bool isSpi(uint8_t type) { return type < kTypeCount && kTypes[type].ctrl >= C_ST7735; }

// ---- shared state -----------------------------------------------------------
U8G2*            g_oled = nullptr;
Adafruit_ST77xx* g_tft = nullptr;
SPIClass*        g_spi = nullptr;
uint8_t          g_addr = 0;        // OLED I2C address
uint8_t          g_activeType = 0xFF;
String           g_error;           // why the configured display is not running
uint32_t         g_gen = 0;         // I2C bus generation the OLED was initialised on
uint32_t         g_lastDraw = 0;
String           g_msg;             // full-screen message ("" = normal status screen)
uint32_t         g_msgUntil = 0;    // 0 = no timeout
bool             g_full = true;     // TFT: next render repaints everything
String           g_evt;             // last input change, shown in place of the IP ("" = none)
uint32_t         g_evtUntil = 0;
const uint32_t   EVENT_MS = 10000;

String uptimeText() {
  uint32_t s = millis() / 1000;
  char b[24];
  snprintf(b, sizeof(b), "Up %lud %02luh %02lum %02lus", (unsigned long)(s / 86400), (unsigned long)(s / 3600 % 24),
           (unsigned long)(s / 60 % 60), (unsigned long)(s % 60));
  return b;
}

const char* statusText() {
  switch (Net::state()) {
    case NetState::ETH_WAIT_LINK:   return "Checking Ethernet..";
    case NetState::ETH_WAIT_IP:     return "Ethernet DHCP...";
    case NetState::WIFI_CONNECTING: return "WiFi connecting...";
    case NetState::AP_MODE:         return "AP ACTIVE";
    default:                        return "Online";
  }
}

String ipText() {
  IPAddress ip = Net::activeIp();
  return ip == IPAddress(0, 0, 0, 0) ? String("No IP yet") : ip.toString();
}

String line4Text() {
  return Net::state() == NetState::AP_MODE ? Net::apSsid() : Net::hostname() + ".local";
}

bool ethIconOn() { return Net::ethHasIp() || (Net::ethLink() && (millis() / 500) % 2); }  // blinks waiting for DHCP
bool wifiIconOn() { return WiFi.status() == WL_CONNECTED; }

void release() {
  if (g_oled) { g_oled->clearDisplay(); g_oled->setPowerSave(1); }
  delete g_oled;
  g_oled = nullptr;
  if (g_tft) { g_tft->fillScreen(ST77XX_BLACK); g_tft->enableDisplay(false); }
  delete g_tft;
  g_tft = nullptr;
  if (g_spi) { g_spi->end(); delete g_spi; g_spi = nullptr; }
  g_addr = 0;
  g_activeType = 0xFF;
}

// =============================================================================
// I2C OLED (U8g2, monochrome 128x64)
// =============================================================================

void oledIconWifi(int x, int y) {
  int cx = x + 6, cy = y + 9;
  g_oled->drawDisc(cx, cy, 1);
  for (int r : {4, 7, 10}) g_oled->drawCircle(cx, cy, r, U8G2_DRAW_UPPER_LEFT | U8G2_DRAW_UPPER_RIGHT);
}

void oledIconEth(int x, int y) {
  g_oled->drawFrame(x, y + 1, 13, 9);
  g_oled->drawBox(x + 4, y + 7, 5, 3);
  for (int i = 0; i < 4; i++) g_oled->drawVLine(x + 3 + i * 2, y + 3, 2);
  g_oled->setDrawColor(0);
  g_oled->drawBox(x + 5, y + 8, 3, 2);
  g_oled->setDrawColor(1);
}

void oledHeader() {
  g_oled->setFont(u8g2_font_helvB10_tr);
  g_oled->drawStr(0, 12, "LOGIX");
  int x = 128;
  if (ethIconOn()) { x -= 13; oledIconEth(x, 2); x -= 4; }
  if (wifiIconOn()) { x -= 13; oledIconWifi(x, 2); x -= 4; }
  if (Net::apActive()) {
    x -= 15;
    g_oled->drawRBox(x, 2, 15, 10, 2);
    g_oled->setDrawColor(0);
    g_oled->setFont(u8g2_font_5x8_tr);
    g_oled->drawStr(x + 3, 10, "AP");
    g_oled->setDrawColor(1);
  }
}

void oledRender() {
  g_oled->clearBuffer();
  oledHeader();
  if (g_msg.length()) {
    g_oled->setFont(u8g2_font_helvB12_tr);
    int w = g_oled->getStrWidth(g_msg.c_str());
    g_oled->drawStr(w < 128 ? (128 - w) / 2 : 0, 40, g_msg.c_str());
    g_oled->setFont(u8g2_font_5x8_tr);
    String v = String(FW_NAME) + " v" + FW_VERSION;
    g_oled->drawStr((128 - g_oled->getStrWidth(v.c_str())) / 2, 60, v.c_str());
  } else {
    if (g_evt.length()) {
      // Inverted bar so an input event stands out from the IP address.
      g_oled->setFont(u8g2_font_7x13B_tr);
      if (g_oled->getStrWidth(g_evt.c_str()) > 124) g_oled->setFont(u8g2_font_6x10_tr);
      g_oled->drawBox(0, 17, 128, 14);
      g_oled->setDrawColor(0);
      g_oled->drawStr(2, 29, g_evt.c_str());
      g_oled->setDrawColor(1);
    } else {
      g_oled->setFont(u8g2_font_7x13B_tr);
      g_oled->drawStr(0, 29, ipText().c_str());
    }
    g_oled->setFont(u8g2_font_6x10_tr);
    const char* st = statusText();
    if (Net::state() == NetState::AP_MODE) {
      g_oled->drawBox(0, 32, g_oled->getStrWidth(st) + 4, 11);
      g_oled->setDrawColor(0);
      g_oled->drawStr(2, 41, st);
      g_oled->setDrawColor(1);
    } else {
      g_oled->drawStr(0, 41, st);
    }
    g_oled->setFont(u8g2_font_5x8_tr);
    g_oled->drawStr(0, 52, line4Text().c_str());
    g_oled->setFont(u8g2_font_6x10_tr);
    g_oled->drawStr(0, 63, uptimeText().c_str());
  }
  g_oled->sendBuffer();
}

void oledInit(const DispType& t) {
  uint8_t addr = I2CBus::oledAddr();
  if (!addr) { g_error = "No OLED detected on the I2C bus (0x3C / 0x3D)"; return; }
  if (t.ctrl == C_SH1106) g_oled = new U8G2_SH1106_128X64_NONAME_F_HW_I2C(U8G2_R0, U8X8_PIN_NONE);
  else                    g_oled = new U8G2_SSD1306_128X64_NONAME_F_HW_I2C(U8G2_R0, U8X8_PIN_NONE);
  g_addr = addr;
  g_oled->setI2CAddress(addr << 1);
  g_oled->setBusClock(settings.i2cFreq);  // keep the bus at the configured speed
  g_oled->begin();                       // Wire is already running: U8g2 just reuses it
  g_oled->setFlipMode(settings.disp.rotation >= 2 ? 1 : 0);
  g_oled->setContrast(200);
  Serial.printf("[DISP] %s at 0x%02X\n", t.name, addr);
}

// =============================================================================
// SPI TFT (Adafruit ST7735 / ST7789, colour, any size)
// =============================================================================

uint16_t C_BG, C_HDR, C_TXT, C_DIM, C_IP, C_OK, C_WARN, C_OFF;

struct Row { int16_t y, h; uint8_t size; String text; uint16_t color; };
Row     g_rows[5];        // 0 label, 1 ip, 2 status, 3 hostname/ssid, 4 uptime
uint8_t g_hdrH = 0, g_scale = 1;
int     g_iconKey = -1;

int textW(const String& s, uint8_t size) { return s.length() * 6 * size; }

// Largest text size <= maxSize that fits the screen width (min 1).
uint8_t fitSize(const String& s, uint8_t maxSize) {
  int w = g_tft->width() - 4;
  for (uint8_t k = maxSize; k > 1; k--) if (textW(s, k) <= w) return k;
  return 1;
}

void tftLayout() {
  int w = g_tft->width(), h = g_tft->height();
  g_scale = (w >= 200 && h >= 200) ? 2 : 1;
  uint8_t s = g_scale;
  g_hdrH = 10 * s + 6;
  uint8_t ipSize = s + 1;
  int heights[5] = {8 * s + 4, 8 * ipSize + 6, 8 * s + 8, 8 * s + 6, 8 * s + 6};
  int total = g_hdrH;
  for (int v : heights) total += v;
  int gap = h > total ? (h - total) / 6 : 0;   // spread rows over tall screens
  int y = g_hdrH + gap;
  uint8_t sizes[5] = {s, ipSize, s, s, s};
  for (int i = 0; i < 5; i++) {
    g_rows[i].y = y; g_rows[i].h = heights[i]; g_rows[i].size = sizes[i];
    g_rows[i].text = "\x01"; g_rows[i].color = 0;   // force first draw
    y += heights[i] + gap;
  }
}

void tftIconEth(int x, int y, uint8_t s, uint16_t c) {
  g_tft->drawRect(x, y + 1 * s, 13 * s, 9 * s, c);
  g_tft->fillRect(x + 4 * s, y + 7 * s, 5 * s, 3 * s, c);
  for (int i = 0; i < 4; i++) g_tft->fillRect(x + (3 + i * 2) * s, y + 3 * s, s, 2 * s, c);
  g_tft->fillRect(x + 5 * s, y + 8 * s, 3 * s, 2 * s, C_HDR);
}

void tftIconWifi(int x, int y, uint8_t s, uint16_t c) {
  int cx = x + 6 * s, cy = y + 9 * s;
  g_tft->fillCircle(cx, cy, s, c);
  for (int r : {4, 7, 10})
    for (uint8_t k = 0; k < s; k++) g_tft->drawCircleHelper(cx, cy, r * s - k, 0x1 | 0x2, c);
}

void tftHeader(bool force) {
  uint8_t s = g_scale;
  bool eth = ethIconOn(), wifi = wifiIconOn(), ap = Net::apActive();
  int key = eth | wifi << 1 | ap << 2;
  if (force) {
    g_tft->fillRect(0, 0, g_tft->width(), g_hdrH, C_HDR);
    g_tft->setTextColor(C_TXT, C_HDR);
    g_tft->setTextSize(s + (g_tft->width() >= 160 ? 1 : 0));
    g_tft->setCursor(4, (g_hdrH - 8 * (s + (g_tft->width() >= 160 ? 1 : 0))) / 2 + 1);
    g_tft->print("LOGIX");
    g_iconKey = -1;
  }
  if (key == g_iconKey) return;
  g_iconKey = key;
  int iconsW = (13 + 4 + 13 + 4 + 17) * s;
  int x = g_tft->width() - 2;
  int y = (g_hdrH - 10 * s) / 2;
  g_tft->fillRect(x - iconsW, 0, iconsW + 2, g_hdrH, C_HDR);
  x -= 13 * s; tftIconEth(x, y, s, eth ? C_OK : C_OFF);
  x -= 17 * s; tftIconWifi(x, y, s, wifi ? C_OK : C_OFF);
  if (ap) {
    x -= 19 * s;
    g_tft->fillRoundRect(x, y, 17 * s, 10 * s, 2 * s, C_WARN);
    g_tft->setTextColor(C_BG, C_WARN);
    g_tft->setTextSize(s);
    g_tft->setCursor(x + 3 * s, y + 1 * s + (s > 1 ? 1 : 0));
    g_tft->print("AP");
  }
}

void tftRow(uint8_t i, const String& text, uint16_t color, bool boxed = false) {
  Row& r = g_rows[i];
  if (r.y + r.h > g_tft->height()) return;          // screen too short for this row
  if (r.text == text && r.color == color) return;   // unchanged -> no redraw (no flicker)
  r.text = text; r.color = color;
  g_tft->fillRect(0, r.y, g_tft->width(), r.h, C_BG);
  uint8_t sz = fitSize(text, r.size);
  int ty = r.y + (r.h - 8 * sz) / 2;
  if (boxed) {
    g_tft->fillRoundRect(2, r.y + 1, textW(text, sz) + 8, r.h - 2, 3, color);
    g_tft->setTextColor(C_BG, color);
    g_tft->setCursor(6, ty);
  } else {
    g_tft->setTextColor(color, C_BG);
    g_tft->setCursor(4, ty);
  }
  g_tft->setTextSize(sz);
  g_tft->print(text);
}

void tftRender() {
  if (g_msg.length()) {
    if (g_full) {
      g_tft->fillScreen(C_BG);
      tftHeader(true);
      uint8_t sz = fitSize(g_msg, g_scale + 1);
      int y = g_hdrH + (g_tft->height() - g_hdrH) / 2 - 8 * sz;
      g_tft->setTextColor(C_WARN, C_BG);
      g_tft->setTextSize(sz);
      g_tft->setCursor((g_tft->width() - textW(g_msg, sz)) / 2, y);
      g_tft->print(g_msg);
      String v = String(FW_NAME) + " v" + FW_VERSION;
      g_tft->setTextColor(C_DIM, C_BG);
      g_tft->setTextSize(1);
      g_tft->setCursor((g_tft->width() - textW(v, 1)) / 2, g_tft->height() - 12);
      g_tft->print(v);
      g_full = false;
    } else {
      tftHeader(false);
    }
    return;
  }
  if (g_full) {
    g_tft->fillScreen(C_BG);
    tftLayout();
    tftHeader(true);
    g_full = false;
  } else {
    tftHeader(false);
  }
  NetState st = Net::state();
  bool up = st == NetState::ETH_UP || st == NetState::WIFI_UP;
  tftRow(0, Net::activeInterface(), C_DIM);
  if (g_evt.length()) tftRow(1, g_evt, C_WARN, true);
  else tftRow(1, ipText(), C_IP);
  tftRow(2, statusText(), st == NetState::AP_MODE ? C_WARN : up ? C_OK : C_WARN, st == NetState::AP_MODE);
  tftRow(3, line4Text(), C_TXT);
  tftRow(4, uptimeText(), C_DIM);
}

bool spiPinOk(uint8_t p) {
  for (uint8_t a : kSpiPins) if (a == p) return true;
  return false;
}

// Validate SPI pins: allowed, distinct, not used by I2C.
bool checkSpiPins(const DisplayConfig& c, String& err) {
  const uint8_t pins[] = {c.cs, c.dc, c.mosi, c.sclk, c.rst};
  const char* names[] = {"CS", "DC", "MOSI", "SCLK", "RST"};
  for (int i = 0; i < 5; i++) {
    if (pins[i] == PIN_NONE && i == 4) continue;
    if (!spiPinOk(pins[i])) { err = String(names[i]) + ": GPIO" + pins[i] + " is not usable for the display"; return false; }
    if (pins[i] == settings.i2cSda || pins[i] == settings.i2cScl) {
      err = String(names[i]) + ": GPIO" + pins[i] + " is used by I2C - move I2C on the GPIO Config page first";
      return false;
    }
    for (int j = 0; j < i; j++)
      if (pins[i] == pins[j]) { err = String(names[i]) + " and " + names[j] + " use the same pin"; return false; }
  }
  return true;
}

void tftInit(const DispType& t) {
  const DisplayConfig& c = settings.disp;
  if (!checkSpiPins(c, g_error)) { Serial.printf("[DISP] %s\n", g_error.c_str()); return; }
  // Hardware SPI routed to the chosen pins (must be started before the driver, which would
  // otherwise begin() it on the default VSPI pins 18/23 that the Ethernet PHY uses).
  g_spi = new SPIClass(VSPI);
  g_spi->begin(c.sclk, -1, c.mosi, -1);
  int8_t rst = c.rst == PIN_NONE ? -1 : c.rst;
  if (t.ctrl == C_ST7735) {
    auto* d = new Adafruit_ST7735(g_spi, c.cs, c.dc, rst);
    d->initR(t.tab);
    d->setSPISpeed(27000000);
    g_tft = d;
  } else {
    auto* d = new Adafruit_ST7789(g_spi, c.cs, c.dc, rst);
    d->init(t.w, t.h);
    d->setSPISpeed(40000000);
    g_tft = d;
  }
  g_tft->setRotation(c.rotation & 3);
  // ST7789 panels are normally driven inverted; the option flips the default.
  g_tft->invertDisplay(t.ctrl == C_ST7789 ? !c.invert : c.invert);
  g_tft->setTextWrap(false);
  C_BG = ST77XX_BLACK;           C_TXT = ST77XX_WHITE;
  C_HDR = g_tft->color565(10, 40, 90);
  C_DIM = g_tft->color565(140, 140, 140);
  C_IP = g_tft->color565(90, 200, 255);
  C_OK = g_tft->color565(60, 220, 90);
  C_WARN = g_tft->color565(255, 170, 0);
  C_OFF = g_tft->color565(70, 80, 100);
  g_full = true;
  Serial.printf("[DISP] %s, CS=%u DC=%u RST=%d MOSI=%u SCLK=%u, rotation %u\n", t.name, c.cs, c.dc, rst, c.mosi,
                c.sclk, c.rotation * 90);
}

// =============================================================================

void initDisplay() {
  g_gen = I2CBus::generation();
  release();
  g_error = "";
  const DisplayConfig& c = settings.disp;
  if (!c.enabled) { g_error = "Display turned off"; return; }
  if (c.type >= kTypeCount) { g_error = "Unknown display type"; return; }
  const DispType& t = kTypes[c.type];
  if (isSpi(c.type)) tftInit(t);
  else oledInit(t);
  if (g_oled || g_tft) g_activeType = c.type;
}

void render() {
  if (g_oled) oledRender();
  else if (g_tft) tftRender();
  g_lastDraw = millis();
}

void setMsg(const String& m) {
  if (m != g_msg) g_full = true;
  g_msg = m;
}

}  // namespace

namespace Display {

void begin() {
  initDisplay();
  message("BOOTING...");
}

void loop() {
  // I2C bus restarted / rescanned: OLEDs re-detect (SPI displays are unaffected).
  if (g_gen != I2CBus::generation()) {
    if (!isSpi(settings.disp.type)) { initDisplay(); render(); }
    g_gen = I2CBus::generation();
  }
  if (g_msg.length() && g_msgUntil && (int32_t)(millis() - g_msgUntil) >= 0) { setMsg(""); render(); }
  if (g_evt.length() && (int32_t)(millis() - g_evtUntil) >= 0) { g_evt = ""; render(); }
  // Boot splash stays until the network state machine settles past its first phase.
  if (g_msg == "BOOTING..." && (Net::state() != NetState::ETH_WAIT_LINK || millis() > 8000)) { setMsg(""); render(); }
  if (millis() - g_lastDraw >= (g_tft ? 250u : 1000u)) render();   // TFT redraws only what changed
}

void message(const char* text, uint32_t ms) {
  setMsg(text ? text : "");
  g_msgUntil = ms ? millis() + ms : 0;
  render();
}

void inputEvent(const String& text) {
  g_evt = text;
  g_evtUntil = millis() + EVENT_MS;
  if (!g_msg.length()) render();   // show it now (full-screen messages keep priority)
}

bool present() { return g_oled || g_tft; }

bool usesPin(uint8_t pin) {
  const DisplayConfig& c = settings.disp;
  if (!c.enabled || !isSpi(c.type)) return false;
  return pin == c.cs || pin == c.dc || pin == c.mosi || pin == c.sclk || (c.rst != PIN_NONE && pin == c.rst);
}

String json() {
  const DisplayConfig& c = settings.disp;
  String types = "[";
  for (uint8_t i = 0; i < kTypeCount; i++) {
    JsonObj t;
    t.num("id", i).str("name", kTypes[i].name).boolean("spi", isSpi(i)).num("w", kTypes[i].w).num("h", kTypes[i].h);
    if (i) types += ',';
    types += t.end();
  }
  types += "]";
  String pins = "[";
  for (size_t i = 0; i < sizeof(kSpiPins); i++) { if (i) pins += ','; pins += kSpiPins[i]; }
  pins += "]";
  char hex[6];
  snprintf(hex, sizeof(hex), "0x%02X", g_addr);
  JsonObj o;
  o.boolean("enabled", c.enabled).num("type", c.type).num("rotation", c.rotation).boolean("invert", c.invert)
   .num("cs", c.cs).num("dc", c.dc).num("rst", c.rst == PIN_NONE ? -1 : c.rst).num("mosi", c.mosi).num("sclk", c.sclk)
   .boolean("active", present()).str("activeName", g_activeType < kTypeCount ? kTypes[g_activeType].name : "")
   .str("addr", g_addr ? hex : "").boolean("oledDetected", I2CBus::oledAddr() != 0).str("inactiveReason", g_error)
   .num("i2cSda", settings.i2cSda).num("i2cScl", settings.i2cScl)
   .raw("types", types).raw("pins", pins);
  return o.end();
}

bool applyConfig(const DisplayConfig& cfg, String& err) {
  if (cfg.type >= kTypeCount) { err = "Unknown display type"; return false; }
  if (cfg.rotation > 3) { err = "Rotation must be 0-3"; return false; }
  if (cfg.enabled && isSpi(cfg.type) && !checkSpiPins(cfg, err)) return false;
  settingsSaveDisplay(cfg);
  initDisplay();
  g_full = true;
  render();
  return true;
}

}  // namespace Display
