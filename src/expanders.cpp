#include "expanders.h"
#include "config.h"
#include "i2c_bus.h"
#include "net_manager.h"
#include <Preferences.h>
#include <Wire.h>

namespace {

// MCP23017 registers (IOCON.BANK = 0, sequential addressing: A then B).
const uint8_t REG_IODIR = 0x00, REG_IPOL = 0x02, REG_GPPU = 0x0C, REG_GPIO = 0x12, REG_OLAT = 0x14;

const char* kTypeKeys[] = {"inactive", "binary", "ibinary", "door", "window", "switch", "output", "relay"};
const char* kTypeLabels[] = {"Inactive", "Binary", "iBinary", "Door", "Window", "Switch", "Output", "Relay"};
static_assert(sizeof(kTypeKeys) / sizeof(kTypeKeys[0]) == (size_t)PinType::T_COUNT, "type table");

const char NAME_SEP = '\x1f';   // separates the 16 names in one NVS string

struct Expander {
  bool     known = false;       // remembered (has a tab)
  bool     present = false;     // answered the last scan
  bool     configured = false;  // registers written since it appeared
  uint8_t  types[16] = {};      // PinType per pin (default INACTIVE)
  String   names[16];           // "" = default name
  uint16_t outputs = 0;         // output latch state, kept across rescans
  uint16_t lastIn = 0;          // last polled GPIO value (input change detection)
  bool     haveIn = false;      // lastIn is valid (false after (re)configuring)
};

Expander    g_exp[8];           // index = address - 0x20
uint32_t    g_gen = 0;
Preferences prefs;
const char* NS = "logix_exp";

const uint32_t POLL_MS = 50;
uint32_t    g_lastPoll = 0;
Expanders::PinHandler g_handlers[4] = {};
uint32_t    g_rev = 1;

bool isOutput(uint8_t t) { return t == (uint8_t)PinType::T_OUTPUT || t == (uint8_t)PinType::T_RELAY; }

String key(char prefix, uint8_t i) {
  char k[8];
  snprintf(k, sizeof(k), "%c%02X", prefix, 0x20 + i);
  return k;
}

void save(uint8_t i) {
  g_rev++;
  Expander& e = g_exp[i];
  prefs.begin(NS, false);
  if (e.known) {
    prefs.putBytes(key('x', i).c_str(), e.types, 16);
    String n;
    for (uint8_t p = 0; p < 16; p++) { if (p) n += NAME_SEP; n += e.names[p]; }
    prefs.putString(key('n', i).c_str(), n);
  } else {
    prefs.remove(key('x', i).c_str());
    prefs.remove(key('n', i).c_str());
  }
  prefs.end();
}

void load() {
  prefs.begin(NS, true);
  for (uint8_t i = 0; i < 8; i++) {
    Expander& e = g_exp[i];
    String k = key('x', i);
    if (!prefs.isKey(k.c_str()) || prefs.getBytes(k.c_str(), e.types, 16) != 16) continue;
    e.known = true;
    for (auto& t : e.types) if (t >= (uint8_t)PinType::T_COUNT) t = (uint8_t)PinType::T_INACTIVE;
    String n = prefs.isKey(key('n', i).c_str()) ? prefs.getString(key('n', i).c_str()) : String();
    int start = 0;
    for (uint8_t p = 0; p < 16 && start <= (int)n.length(); p++) {
      int sep = n.indexOf(NAME_SEP, start);
      if (sep < 0) sep = n.length();
      e.names[p] = n.substring(start, sep);
      start = sep + 1;
    }
  }
  prefs.end();
}

bool writeRegs(uint8_t addr, uint8_t reg, uint16_t v) {
  Wire.beginTransmission(addr);
  Wire.write(reg);
  Wire.write(v & 0xFF);
  Wire.write(v >> 8);
  return Wire.endTransmission() == 0;
}

bool readRegs(uint8_t addr, uint8_t reg, uint16_t& v) {
  Wire.beginTransmission(addr);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom(addr, (uint8_t)2) != 2) return false;
  v = Wire.read();
  v |= (uint16_t)Wire.read() << 8;
  return true;
}

// Push the pin types to the chip: direction, pull-ups, input polarity, output latch.
bool apply(uint8_t i) {
  Expander& e = g_exp[i];
  uint8_t addr = 0x20 + i;
  uint16_t iodir = 0, ipol = 0, gppu = 0;
  for (uint8_t p = 0; p < 16; p++) {
    uint8_t t = e.types[p];
    if (isOutput(t)) continue;                              // IODIR 0 = output
    iodir |= 1u << p;                                       // input
    gppu |= 1u << p;                                        // pull-up on (dry contacts to GND)
    if (t == (uint8_t)PinType::T_IBINARY) ipol |= 1u << p;  // reads inverted
  }
  e.outputs &= ~iodir;
  e.haveIn = false;                                         // new baseline on next poll
  // Latch first so outputs come up in their remembered state, then switch direction.
  bool ok = writeRegs(addr, REG_OLAT, e.outputs) && writeRegs(addr, REG_GPPU, gppu) &&
            writeRegs(addr, REG_IPOL, ipol) && writeRegs(addr, REG_IODIR, iodir);
  e.configured = ok;
  Serial.printf("[EXP] 0x%02X %s (IODIR=%04X GPPU=%04X IPOL=%04X)\n", addr, ok ? "configured" : "write FAILED", iodir,
                gppu, ipol);
  return ok;
}

// Sync with the latest I2C scan: adopt new expanders, (re)configure present ones.
void syncWithScan() {
  g_gen = I2CBus::generation();
  for (uint8_t i = 0; i < 8; i++) {
    Expander& e = g_exp[i];
    bool now = I2CBus::present(0x20 + i);
    if (now && !e.known) {
      e = Expander();
      e.known = true;
      save(i);
      Serial.printf("[EXP] new expander 0x%02X remembered\n", 0x20 + i);
    }
    if (e.present != now) g_rev++;
    e.present = now;
    if (now) apply(i);           // bus was restarted: chip may have been power-cycled too
    else e.configured = false;
  }
}

String pinId(uint8_t addr, uint8_t p) {
  char b[12];
  snprintf(b, sizeof(b), "x%02x_%c%u", addr, p < 8 ? 'a' : 'b', p % 8);
  return b;
}

String defaultName(uint8_t addr, uint8_t p) {
  String host = Net::hostname();
  String suffix = host.substring(host.lastIndexOf('-') + 1);
  suffix.toUpperCase();
  char b[24];
  snprintf(b, sizeof(b), "%s0%02X-%c%u", suffix.c_str(), addr, p < 8 ? 'A' : 'B', p % 8);
  return b;
}

String hexAddr(uint8_t addr) {
  char b[6];
  snprintf(b, sizeof(b), "0x%02X", addr);
  return b;
}

void fillPin(JsonObject o, uint8_t addr, uint8_t p, bool haveState, uint16_t gpio) {
  const Expander& e = g_exp[addr - 0x20];
  uint8_t t = e.types[p];
  o["pin"] = p;
  o["port"] = p < 8 ? "A" : "B";
  o["bit"] = p % 8;
  o["id"] = pinId(addr, p);
  o["name"] = e.names[p].length() ? e.names[p] : defaultName(addr, p);
  o["defaultName"] = e.names[p].isEmpty();
  o["type"] = kTypeKeys[t];
  o["direction"] = t == (uint8_t)PinType::T_INACTIVE ? "unused" : isOutput(t) ? "output" : "input";
  if (t == (uint8_t)PinType::T_INACTIVE || !haveState) o["state"] = nullptr;
  else if (isOutput(t)) o["state"] = (bool)(e.outputs >> p & 1);
  else o["state"] = (bool)(gpio >> p & 1);
}

bool readState(uint8_t addr, uint16_t& gpio) {
  const Expander& e = g_exp[addr - 0x20];
  return e.present && readRegs(addr, REG_GPIO, gpio);
}

// Normalise a friendly name: trim, no control characters, max PIN_NAME_MAX bytes.
bool cleanName(String& n, String& err) {
  n.trim();
  if (n.length() > Expanders::PIN_NAME_MAX) { err = "Name is longer than 32 characters"; return false; }
  for (size_t i = 0; i < n.length(); i++)
    if ((uint8_t)n[i] < 0x20 || n[i] == 0x7F) { err = "Name contains control characters"; return false; }
  return true;
}

uint16_t inputMask(const Expander& e) {
  uint16_t m = 0;
  for (uint8_t p = 0; p < 16; p++)
    if (e.types[p] != (uint8_t)PinType::T_INACTIVE && !isOutput(e.types[p])) m |= 1u << p;
  return m;
}

// Read the input pins of every connected expander and report changed pins.
void pollInputs() {
  for (uint8_t i = 0; i < 8; i++) {
    Expander& e = g_exp[i];
    if (!e.present || !e.configured) continue;
    uint16_t mask = inputMask(e);
    if (!mask) continue;
    uint8_t addr = 0x20 + i;
    uint16_t gpio;
    if (!readRegs(addr, REG_GPIO, gpio)) continue;
    uint16_t changed = e.haveIn ? (gpio ^ e.lastIn) & mask : 0;
    e.lastIn = gpio;
    e.haveIn = true;
    for (uint8_t p = 0; changed && p < 16; p++) {
      if (!(changed >> p & 1)) continue;
      bool st = gpio >> p & 1;
      String name = e.names[p].length() ? e.names[p] : defaultName(addr, p);
      Serial.printf("[EXP] input %s (%s) -> %s\n", pinId(addr, p).c_str(), name.c_str(), st ? "ON" : "OFF");
      for (auto h : g_handlers) if (h) h(addr, p, name, st, false);
    }
  }
}

}  // namespace

namespace Expanders {

void begin() {
  load();
  syncWithScan();
}

void loop() {
  if (g_gen != I2CBus::generation()) syncWithScan();
  if (millis() - g_lastPoll >= POLL_MS) {
    g_lastPoll = millis();
    pollInputs();
  }
}

void onChange(PinHandler h) {
  for (auto& slot : g_handlers) if (!slot || slot == h) { slot = h; return; }
}

uint32_t revision() { return g_rev; }

bool parsePinId(const String& id, uint8_t& addr, uint8_t& pin) {
  // x<2 hex digits>_<a|b><0-7>
  if (id.length() != 6 || (id[0] != 'x' && id[0] != 'X') || id[3] != '_') return false;
  char* end = nullptr;
  String h = id.substring(1, 3);
  long a = strtol(h.c_str(), &end, 16);
  if (*end || a < 0x20 || a > 0x27) return false;
  char port = tolower(id[4]), bit = id[5];
  if ((port != 'a' && port != 'b') || bit < '0' || bit > '7') return false;
  addr = a;
  pin = (port == 'b' ? 8 : 0) + (bit - '0');
  return true;
}

int typeFromKey(const String& k) {
  for (uint8_t t = 0; t < (uint8_t)PinType::T_COUNT; t++)
    if (k.equalsIgnoreCase(kTypeKeys[t])) return t;
  return -1;
}

bool parseAddr(const String& s, uint8_t& addr) {
  char* end = nullptr;
  long v = s.startsWith("0x") || s.startsWith("0X") ? strtol(s.c_str() + 2, &end, 16) : strtol(s.c_str(), &end, 10);
  if (s.isEmpty() || !end || *end) return false;
  if (v < 0x20 || v > 0x27) return false;
  addr = v;
  return true;
}

void pinTypesJson(JsonArray out) {
  for (uint8_t t = 0; t < (uint8_t)PinType::T_COUNT; t++) {
    JsonObject o = out.add<JsonObject>();
    o["key"] = kTypeKeys[t];
    o["name"] = kTypeLabels[t];
    o["direction"] = t == (uint8_t)PinType::T_INACTIVE ? "unused" : isOutput(t) ? "output" : "input";
  }
}

bool expanderJson(uint8_t addr, JsonObject o) {
  if (addr < 0x20 || addr > 0x27 || !g_exp[addr - 0x20].known) return false;
  const Expander& e = g_exp[addr - 0x20];
  uint16_t gpio = 0;
  bool have = readState(addr, gpio);
  o["address"] = addr;
  o["hex"] = hexAddr(addr);
  o["present"] = e.present;
  o["configured"] = e.configured;
  JsonArray pins = o["pins"].to<JsonArray>();
  for (uint8_t p = 0; p < 16; p++) fillPin(pins.add<JsonObject>(), addr, p, have, gpio);
  return true;
}

void listJson(JsonArray out) {
  for (uint8_t i = 0; i < 8; i++)
    if (g_exp[i].known) expanderJson(0x20 + i, out.add<JsonObject>());
}

bool pinJson(uint8_t addr, uint8_t pin, JsonObject o) {
  if (addr < 0x20 || addr > 0x27 || !g_exp[addr - 0x20].known || pin > 15) return false;
  uint16_t gpio = 0;
  bool have = readState(addr, gpio);
  o["address"] = addr;
  o["hex"] = hexAddr(addr);
  o["present"] = g_exp[addr - 0x20].present;
  fillPin(o, addr, pin, have, gpio);
  return true;
}

void ioJson(JsonArray out) {
  for (uint8_t i = 0; i < 8; i++) {
    const Expander& e = g_exp[i];
    if (!e.known) continue;
    uint8_t addr = 0x20 + i;
    uint16_t gpio = 0;
    bool have = readState(addr, gpio);
    for (uint8_t p = 0; p < 16; p++) {
      if (e.types[p] == (uint8_t)PinType::T_INACTIVE) continue;
      JsonObject o = out.add<JsonObject>();
      o["address"] = addr;
      o["hex"] = hexAddr(addr);
      o["present"] = e.present;
      fillPin(o, addr, p, have, gpio);
    }
  }
}

Result update(uint8_t addr, const PinUpdate* updates, size_t count) {
  Result r;
  if (addr < 0x20 || addr > 0x27 || !g_exp[addr - 0x20].known) { r.code = 404; r.error = "Unknown expander"; return r; }
  uint8_t i = addr - 0x20;
  Expander next = g_exp[i];   // validate + build the new state, commit only if all is valid
  bool typesChanged = false, namesChanged = false, outputsChanged = false;
  for (size_t u = 0; u < count; u++) {
    const PinUpdate& up = updates[u];
    if (up.pin > 15) { r.code = 400; r.error = "Pin must be 0-15"; return r; }
    if (up.type >= (int8_t)PinType::T_COUNT) { r.code = 400; r.error = "Invalid pin type"; return r; }
    if (up.type >= 0 && next.types[up.pin] != up.type) { next.types[up.pin] = up.type; typesChanged = true; }
    if (up.setName) {
      String n = up.name;
      if (!cleanName(n, r.error)) { r.code = 400; r.error = "Pin " + String(up.pin) + ": " + r.error; return r; }
      if (n == defaultName(addr, up.pin)) n = "";
      if (next.names[up.pin] != n) { next.names[up.pin] = n; namesChanged = true; }
    }
    if (up.state >= 0) {
      if (!isOutput(next.types[up.pin])) { r.code = 409; r.error = "Pin " + String(up.pin) + " is not an output"; return r; }
      if (!next.present) { r.code = 409; r.error = "Expander is not present"; return r; }
      if (up.state) next.outputs |= 1u << up.pin;
      else next.outputs &= ~(1u << up.pin);
      outputsChanged = true;
    }
  }
  uint16_t switched = (g_exp[i].outputs ^ next.outputs);
  g_exp[i] = next;
  if (typesChanged || namesChanged) save(i);
  if (g_exp[i].present) {
    bool ok = typesChanged ? apply(i) : !outputsChanged || writeRegs(addr, REG_OLAT, g_exp[i].outputs);
    if (!ok) { r.code = 502; r.error = "Saved, but writing to the expander failed"; }
  }
  for (uint8_t p = 0; switched && p < 16; p++) {
    if (!(switched >> p & 1)) continue;
    const Expander& e = g_exp[i];
    String name = e.names[p].length() ? e.names[p] : defaultName(addr, p);
    for (auto h : g_handlers) if (h) h(addr, p, name, e.outputs >> p & 1, true);
  }
  return r;
}

Result forget(uint8_t addr) {
  Result r;
  if (addr < 0x20 || addr > 0x27 || !g_exp[addr - 0x20].known) { r.code = 404; r.error = "Unknown expander"; return r; }
  uint8_t i = addr - 0x20;
  if (g_exp[i].present) { r.code = 409; r.error = "Expander is still connected - it would be re-added"; return r; }
  g_exp[i] = Expander();
  save(i);
  Serial.printf("[EXP] 0x%02X forgotten\n", addr);
  return r;
}

void configJson(JsonObject o) {
  o["format"] = "logix-multi-io/expanders";
  o["version"] = 1;
  o["firmware"] = FW_VERSION;
  o["device"] = Net::hostname();
  JsonArray xs = o["expanders"].to<JsonArray>();
  for (uint8_t i = 0; i < 8; i++) {
    const Expander& e = g_exp[i];
    if (!e.known) continue;
    uint8_t addr = 0x20 + i;
    JsonObject x = xs.add<JsonObject>();
    x["address"] = hexAddr(addr);
    JsonArray pins = x["pins"].to<JsonArray>();
    for (uint8_t p = 0; p < 16; p++) {
      JsonObject po = pins.add<JsonObject>();
      po["pin"] = p;
      po["id"] = pinId(addr, p);
      po["type"] = kTypeKeys[e.types[p]];
      po["name"] = e.names[p].length() ? e.names[p] : defaultName(addr, p);
      po["defaultName"] = e.names[p].isEmpty();
    }
  }
}

Result importConfig(JsonObjectConst in, size_t& nExp, size_t& nPins) {
  Result r;
  nExp = nPins = 0;
  auto fail = [&](const String& msg) { r.code = 400; r.error = msg; return r; };
  const char* fmt = in["format"] | "";
  if (strcmp(fmt, "logix-multi-io/expanders") != 0) return fail("Not an expander config backup (format field missing or wrong)");
  if ((in["version"] | 0) != 1) return fail("Unsupported backup version");
  JsonArrayConst xs = in["expanders"];
  if (xs.isNull()) return fail("expanders must be an array");
  if (xs.size() > 8) return fail("At most 8 expanders");

  Expander next[8];
  for (uint8_t i = 0; i < 8; i++) next[i] = g_exp[i];
  bool touched[8] = {}, typesChanged[8] = {};

  for (JsonObjectConst x : xs) {
    uint8_t addr;
    String a = x["address"].is<int>() ? String(x["address"].as<int>()) : String(x["address"] | "");
    if (!parseAddr(a, addr)) return fail("Bad expander address '" + a + "' (0x20-0x27)");
    uint8_t i = addr - 0x20;
    if (touched[i]) return fail("Expander " + hexAddr(addr) + " is listed twice");
    touched[i] = true;
    Expander& e = next[i];
    if (!e.known) { e = Expander(); e.known = true; }
    JsonArrayConst pins = x["pins"];
    if (pins.isNull() || pins.size() > 16) return fail(hexAddr(addr) + ": pins must be an array of up to 16 entries");
    for (JsonObjectConst po : pins) {
      if (!po["pin"].is<int>() || po["pin"].as<int>() < 0 || po["pin"].as<int>() > 15)
        return fail(hexAddr(addr) + ": every pin needs a pin number 0-15");
      uint8_t p = po["pin"].as<int>();
      String where = hexAddr(addr) + " pin " + String(p) + ": ";
      if (!po["type"].isNull()) {
        int t = typeFromKey(po["type"] | "");
        if (t < 0) return fail(where + "unknown type '" + String(po["type"] | "") + "'");
        if (e.types[p] != t) { e.types[p] = t; typesChanged[i] = true; }
      }
      if (po["defaultName"] | false) {
        e.names[p] = "";
      } else if (!po["name"].isNull()) {
        if (!po["name"].is<const char*>()) return fail(where + "name must be a string");
        String n = po["name"].as<const char*>();
        String err;
        if (!cleanName(n, err)) return fail(where + err);
        if (n == defaultName(addr, p)) n = "";
        e.names[p] = n;
      }
      nPins++;
    }
    nExp++;
  }

  // All valid: commit, persist and push to the chips that are connected.
  bool writeFailed = false;
  for (uint8_t i = 0; i < 8; i++) {
    if (!touched[i]) continue;
    next[i].outputs &= g_exp[i].outputs;
    g_exp[i] = next[i];
    save(i);
    if (g_exp[i].present && typesChanged[i] && !apply(i)) writeFailed = true;
  }
  Serial.printf("[EXP] config imported: %u expander(s), %u pin(s)\n", (unsigned)nExp, (unsigned)nPins);
  if (writeFailed) { r.code = 502; r.error = "Restored, but writing to an expander failed"; }
  return r;
}

}  // namespace Expanders
