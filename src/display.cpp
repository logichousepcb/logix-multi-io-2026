#include "display.h"
#include "config.h"
#include "settings.h"
#include "i2c_bus.h"
#include "net_manager.h"
#include "json_util.h"
#include <U8g2lib.h>
#include <WiFi.h>

namespace {

U8G2*    g_oled = nullptr;
uint8_t  g_addr = 0;
uint8_t  g_driver = 0xFF;
uint32_t g_gen = 0;           // I2C bus generation the display was initialised on
uint32_t g_lastDraw = 0;
String   g_msg;               // full-screen message ("" = normal status screen)
uint32_t g_msgUntil = 0;      // 0 = no timeout

const char* kDrivers[] = {"SSD1306", "SH1106"};

void release() {
  delete g_oled;
  g_oled = nullptr;
  g_addr = 0;
  g_driver = 0xFF;
}

// (Re)create the driver for whatever the last I2C scan found.
void initOled() {
  g_gen = I2CBus::generation();
  uint8_t addr = I2CBus::oledAddr();
  if (!settings.oledEnabled || !addr) {
    if (g_oled) { g_oled->clearDisplay(); g_oled->setPowerSave(1); }
    release();
    return;
  }
  if (!g_oled || g_driver != settings.oledDriver) {
    release();
    if (settings.oledDriver == 1) g_oled = new U8G2_SH1106_128X64_NONAME_F_HW_I2C(U8G2_R0, U8X8_PIN_NONE);
    else                          g_oled = new U8G2_SSD1306_128X64_NONAME_F_HW_I2C(U8G2_R0, U8X8_PIN_NONE);
    g_driver = settings.oledDriver;
  }
  g_addr = addr;
  g_oled->setI2CAddress(addr << 1);
  g_oled->setBusClock(settings.i2cFreq);  // keep the bus at the configured speed
  g_oled->begin();                       // Wire is already running: U8g2 just reuses it
  g_oled->setFlipMode(settings.oledFlip ? 1 : 0);
  g_oled->setContrast(200);
  Serial.printf("[OLED] %s at 0x%02X%s\n", kDrivers[g_driver], addr, settings.oledFlip ? " (flipped)" : "");
}

// ---- icons ------------------------------------------------------------------
// WiFi: dot + three arcs, 13x10, bottom-centre at (x+6, y+9).
void iconWifi(int x, int y) {
  int cx = x + 6, cy = y + 9;
  g_oled->drawDisc(cx, cy, 1);
  for (int r : {4, 7, 10}) g_oled->drawCircle(cx, cy, r, U8G2_DRAW_UPPER_LEFT | U8G2_DRAW_UPPER_RIGHT);
}

// Ethernet: RJ45 socket, 13x10.
void iconEth(int x, int y) {
  g_oled->drawFrame(x, y + 1, 13, 9);
  g_oled->drawBox(x + 4, y + 7, 5, 3);             // latch tab
  for (int i = 0; i < 4; i++) g_oled->drawVLine(x + 3 + i * 2, y + 3, 2);  // contacts
  g_oled->setDrawColor(0);
  g_oled->drawBox(x + 5, y + 8, 3, 2);
  g_oled->setDrawColor(1);
}

// Small inverted "AP" badge.
void badgeAp(int x, int y) {
  g_oled->drawRBox(x, y, 15, 10, 2);
  g_oled->setDrawColor(0);
  g_oled->setFont(u8g2_font_5x8_tr);
  g_oled->drawStr(x + 3, y + 8, "AP");
  g_oled->setDrawColor(1);
}

String uptime() {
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

void drawHeader() {
  g_oled->setFont(u8g2_font_helvB10_tr);
  g_oled->drawStr(0, 12, "LOGIX");

  // Icons right-aligned: [AP] [WiFi] [ETH]
  int x = 128;
  bool ethUp = Net::ethHasIp();
  bool ethLink = Net::ethLink();
  if (ethUp || (ethLink && (millis() / 500) % 2)) { x -= 13; iconEth(x, 2); x -= 4; }  // blinks while waiting for DHCP
  if (WiFi.status() == WL_CONNECTED) { x -= 13; iconWifi(x, 2); x -= 4; }
  if (Net::apActive()) { x -= 15; badgeAp(x, 2); }
}

void drawStatus() {
  drawHeader();

  IPAddress ip = Net::activeIp();
  g_oled->setFont(u8g2_font_7x13B_tr);
  g_oled->drawStr(0, 29, ip == IPAddress(0, 0, 0, 0) ? "No IP yet" : ip.toString().c_str());

  g_oled->setFont(u8g2_font_6x10_tr);
  const char* st = statusText();
  if (Net::state() == NetState::AP_MODE) {       // highlight AP mode
    int w = g_oled->getStrWidth(st);
    g_oled->drawBox(0, 32, w + 4, 11);
    g_oled->setDrawColor(0);
    g_oled->drawStr(2, 41, st);
    g_oled->setDrawColor(1);
  } else {
    g_oled->drawStr(0, 41, st);
  }

  g_oled->setFont(u8g2_font_5x8_tr);
  String l4 = Net::apActive() && Net::state() == NetState::AP_MODE ? Net::apSsid() : Net::hostname() + ".local";
  g_oled->drawStr(0, 52, l4.c_str());

  g_oled->setFont(u8g2_font_6x10_tr);
  g_oled->drawStr(0, 63, uptime().c_str());
}

void drawMessage() {
  drawHeader();
  g_oled->setFont(u8g2_font_helvB12_tr);
  int w = g_oled->getStrWidth(g_msg.c_str());
  g_oled->drawStr(w < 128 ? (128 - w) / 2 : 0, 40, g_msg.c_str());
  g_oled->setFont(u8g2_font_5x8_tr);
  String v = String(FW_NAME) + " v" + FW_VERSION;
  w = g_oled->getStrWidth(v.c_str());
  g_oled->drawStr((128 - w) / 2, 60, v.c_str());
}

void render() {
  if (!g_oled) return;
  g_oled->clearBuffer();
  if (g_msg.length()) drawMessage();
  else drawStatus();
  g_oled->sendBuffer();
  g_lastDraw = millis();
}

}  // namespace

namespace Display {

void begin() {
  initOled();
  message("BOOTING...");
}

void loop() {
  if (g_gen != I2CBus::generation()) { initOled(); render(); }   // bus restarted / rescanned
  if (g_msg.length() && g_msgUntil && (int32_t)(millis() - g_msgUntil) >= 0) { g_msg = ""; render(); }
  // Boot splash stays until the network state machine settles past its first phase.
  if (g_msg == "BOOTING..." && (Net::state() != NetState::ETH_WAIT_LINK || millis() > 8000)) { g_msg = ""; render(); }
  if (millis() - g_lastDraw >= 1000) render();
}

void message(const char* text, uint32_t ms) {
  g_msg = text ? text : "";
  g_msgUntil = ms ? millis() + ms : 0;
  render();
}

bool present() { return g_oled != nullptr; }

String json() {
  JsonObj o;
  char hex[6];
  snprintf(hex, sizeof(hex), "0x%02X", g_addr);
  o.boolean("enabled", settings.oledEnabled).num("driver", settings.oledDriver).boolean("flip", settings.oledFlip)
   .boolean("active", g_oled != nullptr).str("addr", g_addr ? hex : "")
   .boolean("detected", I2CBus::oledAddr() != 0);
  return o.end();
}

bool applyConfig(bool enabled, uint8_t driver, bool flip, String& err) {
  if (driver > 1) { err = "Unknown display driver"; return false; }
  settingsSaveDisplay(enabled, driver, flip);
  initOled();
  render();
  return true;
}

}  // namespace Display
