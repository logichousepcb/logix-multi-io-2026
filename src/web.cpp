#include "web.h"
#include "config.h"
#include "settings.h"
#include "net_manager.h"
#include "i2c_bus.h"
#include "device_info.h"
#include "display.h"
#include "json_util.h"
#include "web_ui.h"
#include "web_setup.h"
#include <WebServer.h>
#include <Update.h>
#include <WiFi.h>

namespace {

WebServer server(80);
uint32_t  g_restartAt = 0;
String    g_updateError;

void scheduleRestart(uint32_t ms = 1000) { Display::message("RESTARTING..."); g_restartAt = millis() + ms; if (!g_restartAt) g_restartAt = 1; }

void sendJson(const String& body, int code = 200) {
  server.sendHeader("Cache-Control", "no-store");
  server.send(code, "application/json", body);
}

void sendOk(const char* msg = "ok") { sendJson(JsonObj().boolean("ok", true).str("message", msg).end()); }
void sendErr(const String& msg, int code = 400) { sendJson(JsonObj().boolean("ok", false).str("error", msg).end(), code); }

// When the setup AP is up, any request for a foreign host is a captive-portal
// probe -> redirect to the setup page.
bool captiveRedirect() {
  if (!Net::apActive()) return false;
  String host = server.hostHeader();
  IPAddress ap = WiFi.softAPIP();
  if (host == ap.toString() || host.startsWith(Net::hostname())) return false;
  // Allow requests reaching us via the ethernet/STA address too.
  if (host == Net::activeIp().toString()) return false;
  server.sendHeader("Location", String("http://") + ap.toString() + "/setup", true);
  server.send(302, "text/plain", "");
  return true;
}

void handleRoot() {
  if (captiveRedirect()) return;
  server.sendHeader("Cache-Control", "no-cache");
  server.send_P(200, "text/html", INDEX_HTML);
}

void handleSetup() {
  server.sendHeader("Cache-Control", "no-cache");
  server.send_P(200, "text/html", SETUP_HTML);
}

void handleSummary() {
  JsonObj o;
  o.str("fwName", FW_NAME).str("fwVersion", FW_VERSION).str("hostname", Net::hostname())
   .str("interface", Net::activeInterface()).str("ip", Net::activeIp().toString())
   .str("state", Net::stateName()).boolean("apActive", Net::apActive()).str("apSsid", Net::apSsid())
   .str("chipModel", ESP.getChipModel()).str("uptime", DeviceInfo::uptimeString())
   .num("heapFree", ESP.getFreeHeap()).num("heapSize", ESP.getHeapSize())
   .num("i2cCount", I2CBus::countKind("mcp23017") + I2CBus::countKind("oled") + I2CBus::countKind("other"))
   .num("mcp23017", I2CBus::countKind("mcp23017")).num("oled", I2CBus::countKind("oled"));
  sendJson(o.end());
}

void handleWifiSave() {
  String ssid = server.arg("ssid");
  String pass = server.arg("pass");
  ssid.trim();
  if (ssid.isEmpty() || ssid.length() > 32) return sendErr("SSID must be 1-32 characters");
  if (pass.length() > 0 && (pass.length() < 8 || pass.length() > 63)) return sendErr("Password must be 8-63 characters (or empty for open networks)");
  settingsSaveWifi(ssid, pass);
  Serial.printf("[WEB] WiFi credentials saved for '%s' - restarting\n", ssid.c_str());
  sendOk("Saved. Restarting to connect...");
  scheduleRestart(1500);
}

void handleWifiForget() {
  settingsClearWifi();
  sendOk("WiFi credentials cleared. Restarting...");
  scheduleRestart(1500);
}

void handleI2cConfig() {
  if (!server.hasArg("sda") || !server.hasArg("scl")) return sendErr("Missing sda/scl");
  String err;
  uint32_t freq = server.hasArg("freq") ? server.arg("freq").toInt() : settings.i2cFreq;
  if (!I2CBus::applyConfig(server.arg("sda").toInt(), server.arg("scl").toInt(), freq, err)) return sendErr(err);
  sendJson(I2CBus::scanJson(false));
}

void handleDisplayConfig() {
  String err;
  bool enabled = server.arg("enabled") == "1" || server.arg("enabled") == "true";
  bool flip = server.arg("flip") == "1" || server.arg("flip") == "true";
  if (!Display::applyConfig(enabled, server.arg("driver").toInt(), flip, err)) return sendErr(err);
  sendJson(Display::json());
}

void handleUpdateDone() {
  bool ok = !Update.hasError() && g_updateError.isEmpty();
  if (ok) {
    sendOk("Update complete. Restarting...");
    scheduleRestart(1500);
  } else {
    Display::message("UPDATE FAILED", 4000);
    sendErr(g_updateError.isEmpty() ? String(Update.errorString()) : g_updateError, 500);
  }
}

void handleUpdateUpload() {
  HTTPUpload& up = server.upload();
  if (up.status == UPLOAD_FILE_START) {
    g_updateError = "";
    Display::message("UPDATING...");
    Serial.printf("[OTA] receiving %s\n", up.filename.c_str());
    if (!Update.begin(UPDATE_SIZE_UNKNOWN, U_FLASH)) g_updateError = Update.errorString();
  } else if (up.status == UPLOAD_FILE_WRITE) {
    if (g_updateError.isEmpty() && Update.write(up.buf, up.currentSize) != up.currentSize)
      g_updateError = Update.errorString();
  } else if (up.status == UPLOAD_FILE_END) {
    if (g_updateError.isEmpty() && !Update.end(true)) g_updateError = Update.errorString();
    Serial.printf("[OTA] %s, %u bytes\n", g_updateError.isEmpty() ? "success" : g_updateError.c_str(), up.totalSize);
  } else if (up.status == UPLOAD_FILE_ABORTED) {
    Update.abort();
    g_updateError = "Upload aborted";
    Display::message("UPDATE FAILED", 4000);
  }
}

void handleNotFound() {
  if (captiveRedirect()) return;
  sendErr("Not found", 404);
}

}  // namespace

namespace Web {

void begin() {
  server.on("/", HTTP_GET, handleRoot);
  server.on("/setup", HTTP_GET, handleSetup);

  // Captive portal probes (Android, iOS/macOS, Windows)
  for (const char* p : {"/generate_204", "/gen_204", "/hotspot-detect.html", "/connecttest.txt",
                        "/ncsi.txt", "/fwlink", "/redirect", "/canonical.html", "/success.txt"}) {
    server.on(p, HTTP_GET, [] {
      server.sendHeader("Location", String("http://") + WiFi.softAPIP().toString() + "/setup", true);
      server.send(302, "text/plain", "");
    });
  }

  server.on("/api/summary", HTTP_GET, handleSummary);
  server.on("/api/info", HTTP_GET, [] { sendJson(DeviceInfo::json()); });
  server.on("/api/net", HTTP_GET, [] { sendJson(Net::statusJson()); });
  server.on("/api/wifi/scan", HTTP_GET, [] { sendJson(Net::scanJson()); });
  server.on("/api/wifi", HTTP_POST, handleWifiSave);
  server.on("/api/wifi/forget", HTTP_POST, handleWifiForget);
  server.on("/api/i2c", HTTP_GET, [] { sendJson(I2CBus::scanJson(false)); });
  server.on("/api/i2c/scan", HTTP_POST, [] { sendJson(I2CBus::scanJson(true)); });
  server.on("/api/i2c/config", HTTP_GET, [] { sendJson(I2CBus::configJson()); });
  server.on("/api/i2c/config", HTTP_POST, handleI2cConfig);
  server.on("/api/display", HTTP_GET, [] { sendJson(Display::json()); });
  server.on("/api/display", HTTP_POST, handleDisplayConfig);
  server.on("/api/restart", HTTP_POST, [] { sendOk("Restarting..."); scheduleRestart(); });
  server.on("/api/factory-reset", HTTP_POST, [] {
    settingsFactoryReset();
    sendOk("All settings erased. Restarting...");
    scheduleRestart(1500);
  });
  server.on("/update", HTTP_POST, handleUpdateDone, handleUpdateUpload);
  server.onNotFound(handleNotFound);

  const char* headers[] = {"Host"};
  server.collectHeaders(headers, 1);
  server.begin();
  Serial.println("[WEB] server started on port 80");
}

void loop() {
  server.handleClient();
  if (g_restartAt && (int32_t)(millis() - g_restartAt) >= 0) {
    Serial.println("[SYS] restarting");
    Serial.flush();
    delay(100);
    ESP.restart();
  }
}

}  // namespace Web
