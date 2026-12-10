#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>

// MQTT client: publishes expander pin states and accepts output commands.
//
// Topics (<base> defaults to "logix/<hostname>"):
//   <base>/status              "online" / "offline" (retained, last will)
//   <base>/<pin id>/state      "ON" / "OFF" (retained) for every active pin, e.g. logix/logix-multiio-7b00/x20_a5/state
//   <base>/<pin id>/set        output / relay pins: "ON", "OFF", "TOGGLE" (also 1/0, true/false)
//
// Optional Home Assistant MQTT discovery (<prefix>/binary_sensor|switch/<hostname>/<pin id>/config):
// inputs become binary sensors (door / window device class), outputs and relays become
// switches, all grouped under one device. Inactive pins are removed from Home Assistant.

namespace Mqtt {

struct Config {
  bool     enabled = false;
  String   host;               // broker host name or IP
  uint16_t port = 1883;
  String   user;
  String   pass;
  String   clientId;           // "" = hostname
  String   baseTopic;          // "" = logix/<hostname>
  bool     discovery = true;   // Home Assistant MQTT discovery
  String   discoveryPrefix = "homeassistant";
};

void   begin();
void   loop();

const Config& config();
String effectiveBaseTopic();
String effectiveClientId();

// Validate + save + reconnect. Fields not flagged in `set` are kept (password: only when setPass).
struct Update {
  bool enabled = false, host = false, port = false, user = false, pass = false, clientId = false,
       baseTopic = false, discovery = false, discoveryPrefix = false;
};
bool   applyConfig(const Config& c, const Update& set, String& err);

void   statusJson(JsonObject out);   // config (no password) + connection status
bool   republish();                  // re-send discovery + all states, false when not connected
void   clearConfig();                // factory reset
}
