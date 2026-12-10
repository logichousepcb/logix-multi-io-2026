#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>

// MCP23017 I/O expanders (I2C 0x20-0x27).
//
// Every expander that is ever detected is remembered (NVS) together with a type
// and a friendly name for each of its 16 pins (GPA0-7 = pins 0-7, GPB0-7 = pins
// 8-15). Remembered expanders keep their config while unplugged and are reported
// as "not present".
//
// Pin types: OUTPUT and RELAY drive the pin as an output; all other types are
// inputs with the internal pull-up on (iBinary reads inverted). INACTIVE pins
// are left as pulled-up inputs.
//
// Each pin has a stable id "x<addr>_<port><bit>", e.g. "x20_a5" (0x20, GPA5),
// meant for MQTT topics / entity ids. The default friendly name follows the
// older Logix naming: "<MAC suffix>0<addr>-<port><bit>", e.g. "7B00020-A5".

enum class PinType : uint8_t { T_INACTIVE, T_BINARY, T_IBINARY, T_DOOR, T_WINDOW, T_SWITCH, T_OUTPUT, T_RELAY, T_COUNT };

namespace Expanders {

constexpr size_t PIN_NAME_MAX = 32;

// One change to one pin; unset fields are left alone.
struct PinUpdate {
  uint8_t pin = 0;
  int8_t  type = -1;        // PinType, -1 = unchanged
  bool    setName = false;  // name "" = back to the default name
  String  name;
  int8_t  state = -1;       // outputs only: 0 / 1, -1 = unchanged
};

struct Result {
  int    code = 200;        // HTTP status to report
  String error;
  bool ok() const { return error.isEmpty(); }
};

void   begin();             // load saved config, adopt any expanders from the first scan
void   loop();              // re-applies config after I2C rescans, adopts newly found expanders,
                            // polls input pins (every 50 ms) and reports changes

// Called when a pin changes state: an input pin (any type except inactive / output /
// relay) read a new value, or an output was switched (REST API / MQTT). state is the
// logical value (already inverted for iBinary). Up to 4 handlers.
using PinHandler = void (*)(uint8_t addr, uint8_t pin, const String& name, bool state, bool output);
void   onChange(PinHandler h);

// Increments whenever pin types / names change or an expander appears / disappears
// (lets MQTT know to re-publish discovery and states).
uint32_t revision();

// "x20_a5" -> address 0x20, pin 5. false if malformed or not 0x20-0x27 / a0-b7.
bool   parsePinId(const String& id, uint8_t& addr, uint8_t& pin);

int    typeFromKey(const String& key);   // "door" -> PinType, -1 if unknown
bool   parseAddr(const String& s, uint8_t& addr);   // "0x20" or "32"

void   pinTypesJson(JsonArray out);
void   listJson(JsonArray out);                          // every remembered expander
bool   expanderJson(uint8_t addr, JsonObject out);       // false = unknown address
bool   pinJson(uint8_t addr, uint8_t pin, JsonObject out);
void   ioJson(JsonArray out);                            // flat list of all active pins

Result update(uint8_t addr, const PinUpdate* updates, size_t count);  // validated all-or-nothing
Result forget(uint8_t addr);                                          // only when not present

// Backup / restore of the whole expander config (types + names, not output states).
// Format: {"format":"logix-multi-io/expanders","version":1,"expanders":[{"address":"0x20",
//   "pins":[{"pin":0,"type":"door","name":"Front door","defaultName":false}, ...]}, ...]}
// Import is validated all-or-nothing; listed expanders are remembered (created if new),
// pins missing from the file and expanders missing from the file are left unchanged.
void   configJson(JsonObject out);
Result importConfig(JsonObjectConst in, size_t& expanders, size_t& pins);
}
