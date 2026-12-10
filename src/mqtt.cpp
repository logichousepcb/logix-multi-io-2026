#include "mqtt.h"
#include "config.h"
#include "expanders.h"
#include "net_manager.h"
#include <Preferences.h>
#include <PubSubClient.h>
#include <WiFiClient.h>

namespace {

const char* NS = "logix_mqtt";
const uint32_t RETRY_MIN_MS = 5000, RETRY_MAX_MS = 60000;
const size_t FIELD_MAX = 64;

Mqtt::Config g_cfg;
WiFiClient   g_net;
PubSubClient g_client(g_net);

uint32_t g_nextAttempt = 0;       // millis() of the next connect attempt
uint32_t g_retryMs = RETRY_MIN_MS;
uint32_t g_connectedAt = 0;
uint32_t g_published = 0, g_received = 0, g_connects = 0;
String   g_lastError;
bool     g_needFull = false;      // re-send discovery + states
uint32_t g_seenRev = 0, g_revAt = 0;
uint16_t g_discSensor[8] = {}, g_discSwitch[8] = {};   // discovery configs sent this session
bool     g_firstRun = true;       // first publishAll() since connecting

// Commands received in the MQTT callback, executed from loop() (outside PubSubClient).
struct Cmd { uint8_t addr, pin; int8_t action; };   // action 0 off, 1 on, 2 toggle
Cmd     g_queue[8];
uint8_t g_qLen = 0;

String host() { return Net::hostname(); }

void load() {
  Preferences p;
  p.begin(NS, true);
  g_cfg.enabled = p.getBool("en", false);
  g_cfg.host = p.getString("host", "");
  g_cfg.port = p.getUShort("port", 1883);
  g_cfg.user = p.getString("user", "");
  g_cfg.pass = p.getString("pass", "");
  g_cfg.clientId = p.getString("cid", "");
  g_cfg.baseTopic = p.getString("base", "");
  g_cfg.discovery = p.getBool("disc", true);
  g_cfg.discoveryPrefix = p.getString("dpfx", "homeassistant");
  p.end();
}

void save() {
  Preferences p;
  p.begin(NS, false);
  p.putBool("en", g_cfg.enabled);
  p.putString("host", g_cfg.host);
  p.putUShort("port", g_cfg.port);
  p.putString("user", g_cfg.user);
  p.putString("pass", g_cfg.pass);
  p.putString("cid", g_cfg.clientId);
  p.putString("base", g_cfg.baseTopic);
  p.putBool("disc", g_cfg.discovery);
  p.putString("dpfx", g_cfg.discoveryPrefix);
  p.end();
}

bool networkUp() {
  NetState s = Net::state();
  return s == NetState::ETH_UP || s == NetState::WIFI_UP;
}

const char* stateText(int s) {
  switch (s) {
    case MQTT_CONNECTION_TIMEOUT:     return "Connection timed out (no reply from the broker)";
    case MQTT_CONNECTION_LOST:        return "Connection lost";
    case MQTT_CONNECT_FAILED:         return "Could not reach the broker (host / port / network)";
    case MQTT_DISCONNECTED:           return "Disconnected";
    case MQTT_CONNECT_BAD_PROTOCOL:   return "Broker refused: protocol version";
    case MQTT_CONNECT_BAD_CLIENT_ID:  return "Broker refused: client id";
    case MQTT_CONNECT_UNAVAILABLE:    return "Broker unavailable";
    case MQTT_CONNECT_BAD_CREDENTIALS:return "Broker refused: bad user name or password";
    case MQTT_CONNECT_UNAUTHORIZED:   return "Broker refused: not authorised";
    default:                          return "Connected";
  }
}

String topic(const String& id, const char* leaf) { return Mqtt::effectiveBaseTopic() + "/" + id + "/" + leaf; }

bool pub(const String& t, const String& payload, bool retain = true) {
  bool ok = g_client.publish(t.c_str(), (const uint8_t*)payload.c_str(), payload.length(), retain);
  if (ok) g_published++;
  return ok;
}

void publishState(const String& id, bool on) { pub(topic(id, "state"), on ? "ON" : "OFF"); }

String discTopic(const char* component, const String& id) {
  return g_cfg.discoveryPrefix + "/" + component + "/" + host() + "/" + id + "/config";
}

// Home Assistant discovery config for one pin (component "binary_sensor" or "switch").
String discPayload(JsonObjectConst p, bool output) {
  String id = p["id"] | "";
  const char* type = p["type"] | "";
  JsonDocument d;
  d["name"] = p["name"] | id.c_str();
  d["uniq_id"] = host() + "_" + id;
  d["obj_id"] = host() + "_" + id;
  d["stat_t"] = topic(id, "state");
  d["avty_t"] = Mqtt::effectiveBaseTopic() + "/status";
  d["pl_on"] = "ON";
  d["pl_off"] = "OFF";
  if (output) {
    d["cmd_t"] = topic(id, "set");
    d["stat_on"] = "ON";
    d["stat_off"] = "OFF";
    if (!strcmp(type, "relay")) d["icon"] = "mdi:electric-switch";
  } else if (!strcmp(type, "door") || !strcmp(type, "window")) {
    d["dev_cla"] = type;
  }
  JsonObject dev = d["dev"].to<JsonObject>();
  dev["ids"].to<JsonArray>().add(host());
  dev["name"] = host();
  dev["mf"] = "LoGiX";
  dev["mdl"] = "Multi IO 2026";
  dev["sw"] = FW_VERSION;
  dev["cu"] = "http://" + Net::activeIp().toString() + "/";
  String s;
  serializeJson(d, s);
  return s;
}

// Discovery for every pin of every remembered expander, then all current states.
void publishAll() {
  g_needFull = false;
  g_seenRev = Expanders::revision();
  JsonDocument doc;
  Expanders::listJson(doc.to<JsonArray>());
  uint16_t sensor[8] = {}, sw[8] = {};
  bool known[8] = {};
  uint32_t n = 0;
  for (JsonObjectConst x : doc.as<JsonArrayConst>()) {
    uint8_t i = (x["address"] | 0) - 0x20;
    if (i > 7) continue;
    known[i] = true;
    bool present = x["present"] | false;
    for (JsonObjectConst p : x["pins"].as<JsonArrayConst>()) {
      uint8_t pin = p["pin"] | 0;
      String id = p["id"] | "";
      const char* dir = p["direction"] | "unused";
      bool output = !strcmp(dir, "output"), unused = !strcmp(dir, "unused");
      if (g_cfg.discovery && !unused) {
        pub(discTopic(output ? "switch" : "binary_sensor", id), discPayload(p, output));
        (output ? sw : sensor)[i] |= 1u << pin;
      }
      if (!unused && present && !p["state"].isNull()) { publishState(id, p["state"].as<bool>()); n++; }
      g_client.loop();   // keep the connection serviced during a long burst
    }
  }
  // Remove Home Assistant entities that are no longer valid (type changed / inactive / forgotten).
  // Discovery configs are retained on the broker, so the first run after connecting also
  // clears the unused component of every pin of the remembered expanders.
  for (uint8_t i = 0; i < 8 && g_cfg.discovery; i++) {
    for (uint8_t pin = 0; pin < 16; pin++) {
      bool hasS = sensor[i] >> pin & 1, hasW = sw[i] >> pin & 1;
      bool clearS = (g_discSensor[i] >> pin & 1) && !hasS;
      bool clearW = (g_discSwitch[i] >> pin & 1) && !hasW;
      if (g_firstRun && known[i]) { clearS |= !hasS; clearW |= !hasW; }
      if (!clearS && !clearW) continue;
      char id[8];
      snprintf(id, sizeof(id), "x%02x_%c%u", 0x20 + i, pin < 8 ? 'a' : 'b', pin % 8);
      if (clearS) pub(discTopic("binary_sensor", id), "");
      if (clearW) pub(discTopic("switch", id), "");
    }
  }
  memcpy(g_discSensor, sensor, sizeof(sensor));
  memcpy(g_discSwitch, sw, sizeof(sw));
  g_firstRun = false;
  Serial.printf("[MQTT] published discovery%s and %u state(s)\n", g_cfg.discovery ? "" : " (off)", (unsigned)n);
}

void onMessage(char* t, uint8_t* payload, unsigned int len) {
  g_received++;
  String tp(t);
  String msg;
  msg.reserve(len);
  for (unsigned i = 0; i < len; i++) msg += (char)payload[i];
  msg.trim();
  msg.toUpperCase();

  if (g_cfg.discovery && tp == g_cfg.discoveryPrefix + "/status") {
    if (msg == "ONLINE") g_needFull = true;   // Home Assistant restarted: re-announce
    return;
  }
  String base = Mqtt::effectiveBaseTopic() + "/";
  if (!tp.startsWith(base) || !tp.endsWith("/set")) return;
  String id = tp.substring(base.length(), tp.length() - 4);
  uint8_t addr, pin;
  if (!Expanders::parsePinId(id, addr, pin)) { g_lastError = "Command for unknown pin id '" + id + "'"; return; }
  int8_t action = -1;
  if (msg == "ON" || msg == "1" || msg == "TRUE") action = 1;
  else if (msg == "OFF" || msg == "0" || msg == "FALSE") action = 0;
  else if (msg == "TOGGLE") action = 2;
  if (action < 0) { g_lastError = "Bad command '" + msg + "' for " + id + " (use ON / OFF / TOGGLE)"; return; }
  if (g_qLen < sizeof(g_queue) / sizeof(g_queue[0])) g_queue[g_qLen++] = {addr, pin, action};
}

void runCommands() {
  for (uint8_t q = 0; q < g_qLen; q++) {
    Cmd c = g_queue[q];
    Expanders::PinUpdate u;
    u.pin = c.pin;
    if (c.action == 2) {
      JsonDocument d;
      if (!Expanders::pinJson(c.addr, c.pin, d.to<JsonObject>()) || d["state"].isNull()) {
        g_lastError = "Cannot toggle " + String(d["id"] | "pin") + ": not an output or expander missing";
        continue;
      }
      u.state = d["state"].as<bool>() ? 0 : 1;
    } else {
      u.state = c.action;
    }
    Expanders::Result r = Expanders::update(c.addr, &u, 1);
    if (!r.ok()) {
      g_lastError = r.error;
      Serial.printf("[MQTT] command failed: %s\n", r.error.c_str());
      // Re-publish the real state so the controller does not show the requested one.
      JsonDocument d;
      if (Expanders::pinJson(c.addr, c.pin, d.to<JsonObject>()) && !d["state"].isNull())
        publishState(d["id"] | "", d["state"].as<bool>());
    }
  }
  g_qLen = 0;
}

void onPinChange(uint8_t addr, uint8_t pin, const String&, bool state, bool) {
  if (!g_client.connected()) return;
  char id[8];
  snprintf(id, sizeof(id), "x%02x_%c%u", addr, pin < 8 ? 'a' : 'b', pin % 8);
  publishState(id, state);
}

void connect() {
  String base = Mqtt::effectiveBaseTopic();
  String will = base + "/status";
  String cid = Mqtt::effectiveClientId();
  g_client.setServer(g_cfg.host.c_str(), g_cfg.port);
  Serial.printf("[MQTT] connecting to %s:%u as %s\n", g_cfg.host.c_str(), g_cfg.port, cid.c_str());
  bool ok = g_cfg.user.length()
                ? g_client.connect(cid.c_str(), g_cfg.user.c_str(), g_cfg.pass.c_str(), will.c_str(), 1, true, "offline")
                : g_client.connect(cid.c_str(), nullptr, nullptr, will.c_str(), 1, true, "offline");
  if (!ok) {
    g_lastError = stateText(g_client.state());
    Serial.printf("[MQTT] connect failed: %s (retry in %lus)\n", g_lastError.c_str(), (unsigned long)(g_retryMs / 1000));
    g_nextAttempt = millis() + g_retryMs;
    g_retryMs = min(g_retryMs * 2, RETRY_MAX_MS);
    return;
  }
  g_retryMs = RETRY_MIN_MS;
  g_connectedAt = millis();
  g_connects++;
  g_lastError = "";
  Serial.println("[MQTT] connected");
  pub(will, "online");
  // Logix device family discovery (LogixDIY Home Assistant integration).
  {
    JsonDocument d;
    d["id"] = Net::deviceId();
    d["model"] = LOGIX_MODEL;
    d["name"] = LOGIX_DEVICE_NAME;
    d["ip"] = Net::activeIp().toString();
    d["fw"] = FW_VERSION;
    d["api"] = LOGIX_API_VERSION;
    String s;
    serializeJson(d, s);
    pub("logix/discovery/" + Net::deviceId(), s);
  }
  g_client.subscribe((base + "/+/set").c_str(), 1);
  if (g_cfg.discovery) g_client.subscribe((g_cfg.discoveryPrefix + "/status").c_str(), 1);
  g_firstRun = true;
  g_needFull = true;
}

void disconnect() {
  if (g_client.connected()) {
    pub(Mqtt::effectiveBaseTopic() + "/status", "offline");
    g_client.disconnect();
  }
  memset(g_discSensor, 0, sizeof(g_discSensor));
  memset(g_discSwitch, 0, sizeof(g_discSwitch));
}

bool validTopic(const String& t, bool allowEmpty, const char* what, String& err) {
  if (t.isEmpty()) { if (allowEmpty) return true; err = String(what) + " is required"; return false; }
  if (t.length() > FIELD_MAX) { err = String(what) + " is longer than 64 characters"; return false; }
  if (t.indexOf('+') >= 0 || t.indexOf('#') >= 0 || t.indexOf(' ') >= 0) { err = String(what) + " must not contain +, # or spaces"; return false; }
  if (t.startsWith("/") || t.endsWith("/") || t.indexOf("//") >= 0) { err = String(what) + " must not start or end with / or contain //"; return false; }
  return true;
}

}  // namespace

namespace Mqtt {

void begin() {
  load();
  g_client.setCallback(onMessage);
  g_client.setBufferSize(1024);   // discovery payloads are ~500 bytes
  g_client.setKeepAlive(30);
  g_client.setSocketTimeout(5);
  g_net.setTimeout(3);            // seconds: limits how long a dead broker can block a connect
  Expanders::onChange(onPinChange);
  g_seenRev = Expanders::revision();
}

void loop() {
  if (!g_cfg.enabled || g_cfg.host.isEmpty() || !networkUp()) {
    if (g_client.connected()) disconnect();
    return;
  }
  if (!g_client.connected()) {
    if (g_connectedAt) {   // was connected: lost it
      g_lastError = stateText(g_client.state());
      Serial.printf("[MQTT] disconnected: %s\n", g_lastError.c_str());
      g_connectedAt = 0;
      g_nextAttempt = millis() + RETRY_MIN_MS;
      memset(g_discSensor, 0, sizeof(g_discSensor));
      memset(g_discSwitch, 0, sizeof(g_discSwitch));
    }
    if ((int32_t)(millis() - g_nextAttempt) >= 0) connect();
    return;
  }
  g_client.loop();
  if (g_qLen) runCommands();
  // Pin types / names / expanders changed: re-announce after a short settle time.
  if (Expanders::revision() != g_seenRev) {
    if (!g_revAt) g_revAt = millis();
    else if (millis() - g_revAt > 1000) { g_revAt = 0; g_needFull = true; }
  }
  if (g_needFull) publishAll();
}

const Config& config() { return g_cfg; }

String effectiveBaseTopic() { return g_cfg.baseTopic.length() ? g_cfg.baseTopic : "logix/" + host(); }
String effectiveClientId() { return g_cfg.clientId.length() ? g_cfg.clientId : host(); }

bool applyConfig(const Config& in, const Update& set, String& err) {
  Config c = g_cfg;
  if (set.enabled) c.enabled = in.enabled;
  if (set.host) { c.host = in.host; c.host.trim(); }
  if (set.port) c.port = in.port;
  if (set.user) c.user = in.user;
  if (set.pass) c.pass = in.pass;
  if (set.clientId) { c.clientId = in.clientId; c.clientId.trim(); }
  if (set.baseTopic) { c.baseTopic = in.baseTopic; c.baseTopic.trim(); }
  if (set.discovery) c.discovery = in.discovery;
  if (set.discoveryPrefix) { c.discoveryPrefix = in.discoveryPrefix; c.discoveryPrefix.trim(); }

  if (c.enabled && c.host.isEmpty()) { err = "Broker host is required to enable MQTT"; return false; }
  if (c.host.length() > FIELD_MAX || c.host.indexOf(' ') >= 0) { err = "Broker host is invalid"; return false; }
  if (c.port == 0) { err = "Port must be 1-65535"; return false; }
  if (c.user.length() > FIELD_MAX || c.pass.length() > FIELD_MAX) { err = "User name / password longer than 64 characters"; return false; }
  if (c.clientId.length() > FIELD_MAX) { err = "Client id is longer than 64 characters"; return false; }
  if (!validTopic(c.baseTopic, true, "Base topic", err)) return false;
  if (!validTopic(c.discoveryPrefix, false, "Discovery prefix", err)) return false;

  disconnect();             // clean "offline" on the old broker / topics
  g_cfg = c;
  save();
  g_lastError = "";
  g_connectedAt = 0;
  g_retryMs = RETRY_MIN_MS;
  g_nextAttempt = millis();  // connect right away with the new settings
  Serial.printf("[MQTT] settings saved (%s)\n", c.enabled ? "enabled" : "disabled");
  return true;
}

void statusJson(JsonObject o) {
  o["enabled"] = g_cfg.enabled;
  o["host"] = g_cfg.host;
  o["port"] = g_cfg.port;
  o["user"] = g_cfg.user;
  o["hasPassword"] = g_cfg.pass.length() > 0;
  o["clientId"] = g_cfg.clientId;
  o["baseTopic"] = g_cfg.baseTopic;
  o["discovery"] = g_cfg.discovery;
  o["discoveryPrefix"] = g_cfg.discoveryPrefix;
  o["effectiveClientId"] = effectiveClientId();
  o["effectiveBaseTopic"] = effectiveBaseTopic();

  JsonObject s = o["status"].to<JsonObject>();
  bool conn = g_client.connected();
  const char* st = !g_cfg.enabled ? "disabled"
                 : g_cfg.host.isEmpty() ? "not_configured"
                 : !networkUp() ? "no_network"
                 : conn ? "connected"
                 : g_lastError.length() ? "error" : "connecting";
  s["state"] = st;
  s["connected"] = conn;
  s["connectedSeconds"] = conn ? (millis() - g_connectedAt) / 1000 : 0;
  s["lastError"] = g_lastError;
  s["published"] = g_published;
  s["received"] = g_received;
  s["connects"] = g_connects;
  if (!conn && g_cfg.enabled && g_lastError.length()) {
    int32_t left = (int32_t)(g_nextAttempt - millis());
    s["retryInSeconds"] = left > 0 ? left / 1000 : 0;
  }
}

bool republish() {
  if (!g_client.connected()) return false;
  publishAll();
  return true;
}

void clearConfig() {
  disconnect();
  Preferences p;
  p.begin(NS, false);
  p.clear();
  p.end();
  g_cfg = Config();
}

}  // namespace Mqtt
