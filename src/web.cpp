// HTTP server: web UI pages + REST API v1 (documented in docs/openapi.yaml,
// served at /api/v1/openapi.yaml and browsable at /api/docs).
#include "web.h"
#include "config.h"
#include "settings.h"
#include "net_manager.h"
#include "i2c_bus.h"
#include "device_info.h"
#include "display.h"
#include "expanders.h"
#include "mqtt.h"
#include "json_util.h"
#include "web_ui.h"
#include "web_setup.h"
#include "openapi_spec.h"   // generated from docs/openapi.yaml by scripts/embed_openapi.py
#include <ArduinoJson.h>
#include <WebServer.h>
#include <uri/UriBraces.h>
#include <Update.h>
#include <WiFi.h>

namespace {

WebServer server(80);
uint32_t  g_restartAt = 0;
String    g_updateError;

void scheduleRestart(uint32_t ms = 1000) {
  Display::message("RESTARTING...");
  g_restartAt = millis() + ms;
  if (!g_restartAt) g_restartAt = 1;
}

// ---- responses ----------------------------------------------------------------

void sendJson(const String& body, int code = 200) {
  server.sendHeader("Cache-Control", "no-store");
  server.sendHeader("Access-Control-Allow-Origin", "*");
  server.send(code, "application/json", body);
}

void sendDoc(const JsonDocument& doc, int code = 200) {
  String s;
  serializeJson(doc, s);
  sendJson(s, code);
}

void sendMsg(const char* msg) { sendJson(JsonObj().str("message", msg).end()); }
void sendErr(const String& msg, int code = 400) { sendJson(JsonObj().str("error", msg).end(), code); }

// Parse a JSON object request body. Sends a 400 and returns false when invalid.
bool readBody(JsonDocument& doc) {
  if (!server.hasArg("plain") || server.arg("plain").isEmpty()) { sendErr("JSON request body required"); return false; }
  DeserializationError e = deserializeJson(doc, server.arg("plain"));
  if (e) { sendErr(String("Invalid JSON: ") + e.c_str()); return false; }
  if (!doc.is<JsonObject>()) { sendErr("JSON body must be an object"); return false; }
  return true;
}

// ---- pages -----------------------------------------------------------------------

// When the setup AP is up, any request for a foreign host is a captive-portal
// probe -> redirect to the setup page.
bool captiveRedirect() {
  if (!Net::apActive()) return false;
  String host = server.hostHeader();
  IPAddress ap = WiFi.softAPIP();
  if (host == ap.toString() || host.startsWith(Net::hostname())) return false;
  if (host == Net::activeIp().toString()) return false;   // reached via ethernet / STA address
  server.sendHeader("Location", String("http://") + ap.toString() + "/setup", true);
  server.send(302, "text/plain", "");
  return true;
}

void handleRoot() {
  if (captiveRedirect()) return;
  server.sendHeader("Cache-Control", "no-cache");
  server.send_P(200, "text/html", INDEX_HTML);
}

const char DOCS_HTML[] PROGMEM = R"html(<!DOCTYPE html>
<html><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Logix Multi IO API</title>
<link rel="stylesheet" href="https://unpkg.com/swagger-ui-dist@5/swagger-ui.css"></head>
<body><div id="ui"><p style="font-family:sans-serif;padding:20px">Loading API docs (needs internet access for the viewer).
The raw spec is at <a href="/api/v1/openapi.yaml">/api/v1/openapi.yaml</a>.</p></div>
<script src="https://unpkg.com/swagger-ui-dist@5/swagger-ui-bundle.js"></script>
<script>SwaggerUIBundle({url:'/api/v1/openapi.yaml',dom_id:'#ui',deepLinking:true,tryItOutEnabled:true})</script>
</body></html>)html";

// ---- API: system -------------------------------------------------------------

void handleStatus() {
  JsonObj o;
  o.str("fwName", FW_NAME).str("fwVersion", FW_VERSION).str("gitRev", FW_GIT_REV).str("hostname", Net::hostname())
   .str("interface", Net::activeInterface()).str("ip", Net::activeIp().toString())
   .str("state", Net::stateName()).boolean("apActive", Net::apActive()).str("apSsid", Net::apSsid())
   .str("chipModel", ESP.getChipModel()).str("uptime", DeviceInfo::uptimeString())
   .unum("uptimeSeconds", millis() / 1000)
   .num("heapFree", ESP.getFreeHeap()).num("heapSize", ESP.getHeapSize())
   .num("i2cCount", I2CBus::countKind("mcp23017") + I2CBus::countKind("oled") + I2CBus::countKind("other"))
   .num("mcp23017", I2CBus::countKind("mcp23017")).num("oled", I2CBus::countKind("oled"))
   .boolean("display", Display::present());
  int rssi = Net::wifiRssi();
  o.raw("rssi", rssi ? String(rssi) : String("null"));
  sendJson(o.end());
}

// Logix device family identity (LogixDIY Home Assistant integration). Never needs a password.
void handleLogixInfo() {
  JsonDocument d;
  d["manufacturer"] = "Logix";
  d["model"] = LOGIX_MODEL;
  d["name"] = LOGIX_DEVICE_NAME;
  d["id"] = Net::deviceId();
  d["mac"] = Net::macAddress();
  d["hostname"] = Net::hostname();
  d["ip"] = Net::activeIp().toString();
  d["fw"] = FW_VERSION;
  d["api"] = LOGIX_API_VERSION;
  d["authRequired"] = false;
  JsonObject cap = d["capabilities"].to<JsonObject>();
  cap["expanders"] = true;
  cap["stateApi"] = "/api/v1/expanders";
  Expanders::pinTypesJson(cap["pinTypes"].to<JsonArray>());
  sendDoc(d);
}

void handleFactoryReset() {
  settingsFactoryReset();
  sendMsg("All settings erased. Restarting...");
  scheduleRestart(1500);
}

void handleFirmwareDone() {
  bool ok = !Update.hasError() && g_updateError.isEmpty();
  if (ok) {
    sendMsg("Update complete. Restarting...");
    scheduleRestart(1500);
  } else {
    Display::message("UPDATE FAILED", 4000);
    sendErr(g_updateError.isEmpty() ? String(Update.errorString()) : g_updateError, 500);
  }
}

void handleFirmwareUpload() {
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

// ---- API: network ------------------------------------------------------------

void handleWifiPut() {
  JsonDocument doc;
  if (!readBody(doc)) return;
  String ssid = doc["ssid"] | "";
  String pass = doc["password"] | "";
  ssid.trim();
  if (ssid.isEmpty() || ssid.length() > 32) return sendErr("ssid must be 1-32 characters");
  if (pass.length() > 0 && (pass.length() < 8 || pass.length() > 63))
    return sendErr("password must be 8-63 characters (or empty for open networks)");
  settingsSaveWifi(ssid, pass);
  Serial.printf("[WEB] WiFi credentials saved for '%s' - restarting\n", ssid.c_str());
  sendMsg("Saved. Restarting to connect...");
  scheduleRestart(1500);
}

void handleWifiDelete() {
  settingsClearWifi();
  sendMsg("WiFi credentials cleared. Restarting...");
  scheduleRestart(1500);
}

// ---- API: I2C ----------------------------------------------------------------

void handleI2cConfigPut() {
  JsonDocument doc;
  if (!readBody(doc)) return;
  if (!doc["sda"].is<int>() || !doc["scl"].is<int>()) return sendErr("sda and scl (integers) are required");
  String err;
  uint32_t freq = doc["frequency"] | settings.i2cFreq;
  if (!I2CBus::applyConfig(doc["sda"].as<int>(), doc["scl"].as<int>(), freq, err)) return sendErr(err);
  sendJson(I2CBus::scanJson(false));
}

// ---- API: display ------------------------------------------------------------

void handleDisplayPut() {
  JsonDocument doc;
  if (!readBody(doc)) return;
  DisplayConfig c = settings.disp;
  auto pin = [&](const char* k, uint8_t& field) {
    if (doc[k].is<int>()) { int v = doc[k]; field = v < 0 ? 255 : v; }   // -1 = not connected (rst only)
  };
  if (doc["enabled"].is<bool>()) c.enabled = doc["enabled"];
  if (doc["type"].is<int>()) c.type = doc["type"];
  if (doc["rotation"].is<int>()) c.rotation = doc["rotation"];
  if (doc["invert"].is<bool>()) c.invert = doc["invert"];
  pin("cs", c.cs); pin("dc", c.dc); pin("rst", c.rst); pin("mosi", c.mosi); pin("sclk", c.sclk);
  String err;
  if (!Display::applyConfig(c, err)) return sendErr(err);
  sendJson(Display::json());
}

// ---- API: expanders ----------------------------------------------------------

bool pathAddr(uint8_t& addr) {
  if (Expanders::parseAddr(server.pathArg(0), addr)) return true;
  sendErr("Expander address must be 0x20-0x27 (hex with 0x, or decimal 32-39)", 404);
  return false;
}

bool pathPin(uint8_t& pin) {
  String s = server.pathArg(1);
  char* end = nullptr;
  long v = strtol(s.c_str(), &end, 10);
  if (s.isEmpty() || *end || v < 0 || v > 15) { sendErr("Pin must be 0-15", 404); return false; }
  pin = v;
  return true;
}

// Fill a PinUpdate from a JSON object ({type?, name?, state?}). Sends 400 on bad input.
bool parsePinUpdate(JsonObjectConst o, Expanders::PinUpdate& u) {
  if (!o["type"].isNull()) {
    int t = Expanders::typeFromKey(o["type"] | "");
    if (t < 0) { sendErr(String("Unknown pin type '") + (o["type"] | "") + "'"); return false; }
    u.type = t;
  }
  if (!o["name"].isNull()) {
    if (!o["name"].is<const char*>()) { sendErr("name must be a string"); return false; }
    u.setName = true;
    u.name = o["name"].as<const char*>();
  }
  if (!o["state"].isNull()) {
    if (!o["state"].is<bool>()) { sendErr("state must be true or false"); return false; }
    u.state = o["state"].as<bool>() ? 1 : 0;
  }
  return true;
}

void sendExpander(uint8_t addr, int code = 200) {
  JsonDocument doc;
  Expanders::expanderJson(addr, doc.to<JsonObject>());
  sendDoc(doc, code);
}

void handleExpandersList() {
  JsonDocument doc;
  Expanders::pinTypesJson(doc["pinTypes"].to<JsonArray>());
  Expanders::listJson(doc["expanders"].to<JsonArray>());
  sendDoc(doc);
}

void handleExpanderGet() {
  uint8_t addr;
  if (!pathAddr(addr)) return;
  JsonDocument doc;
  if (!Expanders::expanderJson(addr, doc.to<JsonObject>())) return sendErr("Unknown expander", 404);
  sendDoc(doc);
}

void handleExpanderPatch() {
  uint8_t addr;
  if (!pathAddr(addr)) return;
  JsonDocument doc;
  if (!readBody(doc)) return;
  JsonArrayConst pins = doc["pins"];
  if (pins.isNull() || pins.size() == 0 || pins.size() > 16) return sendErr("pins must be an array of 1-16 pin changes");
  Expanders::PinUpdate ups[16];
  size_t n = 0;
  for (JsonObjectConst p : pins) {
    if (!p["pin"].is<int>()) return sendErr("Every entry in pins needs a pin number (0-15)");
    ups[n].pin = p["pin"].as<int>();
    if (!parsePinUpdate(p, ups[n])) return;
    n++;
  }
  Expanders::Result r = Expanders::update(addr, ups, n);
  if (!r.ok()) return sendErr(r.error, r.code);
  sendExpander(addr);
}

void handleExpanderDelete() {
  uint8_t addr;
  if (!pathAddr(addr)) return;
  Expanders::Result r = Expanders::forget(addr);
  if (!r.ok()) return sendErr(r.error, r.code);
  sendMsg("Expander forgotten");
}

void handlePinGet() {
  uint8_t addr, pin;
  if (!pathAddr(addr) || !pathPin(pin)) return;
  JsonDocument doc;
  if (!Expanders::pinJson(addr, pin, doc.to<JsonObject>())) return sendErr("Unknown expander", 404);
  sendDoc(doc);
}

void handlePinPatch() {
  uint8_t addr, pin;
  if (!pathAddr(addr) || !pathPin(pin)) return;
  JsonDocument body;
  if (!readBody(body)) return;
  Expanders::PinUpdate u;
  u.pin = pin;
  if (!parsePinUpdate(body.as<JsonObjectConst>(), u)) return;
  Expanders::Result r = Expanders::update(addr, &u, 1);
  if (!r.ok()) return sendErr(r.error, r.code);
  JsonDocument doc;
  Expanders::pinJson(addr, pin, doc.to<JsonObject>());
  sendDoc(doc);
}

void handleExpanderConfigGet() {
  JsonDocument doc;
  Expanders::configJson(doc.to<JsonObject>());
  server.sendHeader("Content-Disposition", "attachment; filename=\"" + Net::hostname() + "-expanders.json\"");
  sendDoc(doc);
}

void handleExpanderConfigPut() {
  JsonDocument doc;
  if (!readBody(doc)) return;
  size_t nExp = 0, nPins = 0;
  Expanders::Result r = Expanders::importConfig(doc.as<JsonObjectConst>(), nExp, nPins);
  if (!r.ok()) return sendErr(r.error, r.code);
  sendJson(JsonObj()
               .str("message", "Restored " + String(nExp) + " expander(s), " + String(nPins) + " pin(s)")
               .num("expanders", nExp)
               .num("pins", nPins)
               .end());
}

// ---- API: MQTT -----------------------------------------------------------------

void sendMqtt() {
  JsonDocument doc;
  Mqtt::statusJson(doc.to<JsonObject>());
  sendDoc(doc);
}

void handleMqttPut() {
  JsonDocument doc;
  if (!readBody(doc)) return;
  Mqtt::Config c;
  Mqtt::Update set;
  auto str = [&](const char* key, String& dst, bool& flag) -> bool {
    if (doc[key].isNull()) return true;
    if (!doc[key].is<const char*>()) { sendErr(String(key) + " must be a string"); return false; }
    dst = doc[key].as<const char*>();
    flag = true;
    return true;
  };
  auto boolean = [&](const char* key, bool& dst, bool& flag) -> bool {
    if (doc[key].isNull()) return true;
    if (!doc[key].is<bool>()) { sendErr(String(key) + " must be true or false"); return false; }
    dst = doc[key].as<bool>();
    flag = true;
    return true;
  };
  if (!boolean("enabled", c.enabled, set.enabled) || !str("host", c.host, set.host) || !str("user", c.user, set.user) ||
      !str("password", c.pass, set.pass) || !str("clientId", c.clientId, set.clientId) ||
      !str("baseTopic", c.baseTopic, set.baseTopic) || !boolean("discovery", c.discovery, set.discovery) ||
      !str("discoveryPrefix", c.discoveryPrefix, set.discoveryPrefix))
    return;
  if (!doc["port"].isNull()) {
    if (!doc["port"].is<int>() || doc["port"].as<int>() < 1 || doc["port"].as<int>() > 65535)
      return sendErr("port must be a number 1-65535");
    c.port = doc["port"].as<int>();
    set.port = true;
  }
  String err;
  if (!Mqtt::applyConfig(c, set, err)) return sendErr(err);
  sendMqtt();
}

void handleMqttRepublish() {
  if (!Mqtt::republish()) return sendErr("Not connected to the MQTT broker", 409);
  sendMsg("Discovery and states published");
}

void handleIo() {
  JsonDocument doc;
  Expanders::ioJson(doc.to<JsonArray>());
  sendDoc(doc);
}

// ---- misc ----------------------------------------------------------------------

void handleNotFound() {
  if (server.method() == HTTP_OPTIONS) {   // CORS preflight for API clients on other origins
    server.sendHeader("Access-Control-Allow-Origin", "*");
    server.sendHeader("Access-Control-Allow-Methods", "GET, POST, PUT, PATCH, DELETE, OPTIONS");
    server.sendHeader("Access-Control-Allow-Headers", "Content-Type");
    server.send(204);
    return;
  }
  if (captiveRedirect()) return;
  sendErr("Not found", 404);
}

}  // namespace

namespace Web {

void begin() {
  server.on("/", HTTP_GET, handleRoot);
  server.on("/setup", HTTP_GET, [] {
    server.sendHeader("Cache-Control", "no-cache");
    server.send_P(200, "text/html", SETUP_HTML);
  });
  server.on("/api/docs", HTTP_GET, [] { server.send_P(200, "text/html", DOCS_HTML); });

  // Captive portal probes (Android, iOS/macOS, Windows)
  for (const char* p : {"/generate_204", "/gen_204", "/hotspot-detect.html", "/connecttest.txt",
                        "/ncsi.txt", "/fwlink", "/redirect", "/canonical.html", "/success.txt"}) {
    server.on(p, HTTP_GET, [] {
      server.sendHeader("Location", String("http://") + WiFi.softAPIP().toString() + "/setup", true);
      server.send(302, "text/plain", "");
    });
  }

  // ---- REST API v1 ----
  server.on("/api/v1/openapi.yaml", HTTP_GET, [] {
    server.sendHeader("Access-Control-Allow-Origin", "*");
    server.send_P(200, "application/yaml", OPENAPI_YAML);
  });
  server.on("/api/info", HTTP_GET, handleLogixInfo);
  server.on("/api/v1/status", HTTP_GET, handleStatus);
  server.on("/api/v1/system", HTTP_GET, [] { sendJson(DeviceInfo::json()); });
  server.on("/api/v1/system/restart", HTTP_POST, [] { sendMsg("Restarting..."); scheduleRestart(); });
  server.on("/api/v1/system/factory-reset", HTTP_POST, handleFactoryReset);
  server.on("/api/v1/system/firmware", HTTP_POST, handleFirmwareDone, handleFirmwareUpload);

  server.on("/api/v1/network", HTTP_GET, [] { sendJson(Net::statusJson()); });
  server.on("/api/v1/network/ethernet/diagnostics", HTTP_GET, [] { sendJson(Net::ethDiagnostics()); });
  server.on("/api/v1/network/ethernet/link-test", HTTP_POST, [] { sendJson(Net::ethLinkTest()); });
  server.on("/api/v1/network/wifi/scan", HTTP_GET, [] { sendJson(Net::scanJson()); });
  server.on("/api/v1/network/wifi", HTTP_PUT, handleWifiPut);
  server.on("/api/v1/network/wifi", HTTP_DELETE, handleWifiDelete);

  server.on("/api/v1/i2c", HTTP_GET, [] { sendJson(I2CBus::scanJson(false)); });
  server.on("/api/v1/i2c/scan", HTTP_POST, [] { sendJson(I2CBus::scanJson(true)); });
  server.on("/api/v1/i2c/config", HTTP_GET, [] { sendJson(I2CBus::configJson()); });
  server.on("/api/v1/i2c/config", HTTP_PUT, handleI2cConfigPut);

  server.on("/api/v1/display", HTTP_GET, [] { sendJson(Display::json()); });
  server.on("/api/v1/display", HTTP_PUT, handleDisplayPut);

  server.on("/api/v1/mqtt", HTTP_GET, sendMqtt);
  server.on("/api/v1/mqtt", HTTP_PUT, handleMqttPut);
  server.on("/api/v1/mqtt/republish", HTTP_POST, handleMqttRepublish);

  server.on("/api/v1/io", HTTP_GET, handleIo);
  server.on("/api/v1/expanders", HTTP_GET, handleExpandersList);
  // Must be registered before /expanders/{} so "config" is not taken as an address.
  server.on("/api/v1/expanders/config", HTTP_GET, handleExpanderConfigGet);
  server.on("/api/v1/expanders/config", HTTP_PUT, handleExpanderConfigPut);
  server.on(UriBraces("/api/v1/expanders/{}"), HTTP_GET, handleExpanderGet);
  server.on(UriBraces("/api/v1/expanders/{}"), HTTP_PATCH, handleExpanderPatch);
  server.on(UriBraces("/api/v1/expanders/{}"), HTTP_DELETE, handleExpanderDelete);
  server.on(UriBraces("/api/v1/expanders/{}/pins/{}"), HTTP_GET, handlePinGet);
  server.on(UriBraces("/api/v1/expanders/{}/pins/{}"), HTTP_PATCH, handlePinPatch);

  server.onNotFound(handleNotFound);

  const char* headers[] = {"Host"};
  server.collectHeaders(headers, 1);
  server.begin();
  Serial.println("[WEB] server started on port 80, API docs at /api/docs");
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
