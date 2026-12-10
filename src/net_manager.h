#pragma once
#include <Arduino.h>

// Network bring-up order:
//   1. Ethernet (WT32-ETH01 LAN8720) - wait for link, then DHCP.
//   2. No ethernet -> WiFi station with saved credentials.
//   3. No credentials (or WiFi fails) -> setup access point + captive portal.
// Ethernet is always preferred: if a cable is plugged in later and gets an IP,
// WiFi / AP are shut down.

enum class NetState : uint8_t {
  ETH_WAIT_LINK,
  ETH_WAIT_IP,
  ETH_UP,
  WIFI_CONNECTING,
  WIFI_UP,
  AP_MODE,
};

namespace Net {
void        begin();
void        loop();
NetState    state();
const char* stateName();
String      hostname();
String      deviceId();      // WiFi STA MAC, lowercase hex without separators (Logix device id)
String      macAddress();    // WiFi STA MAC "AA:BB:CC:DD:EE:FF"
int         wifiRssi();      // dBm, 0 when not on WiFi
String      apSsid();
bool        apActive();
bool        ethLink();
bool        ethHasIp();
IPAddress   activeIp();
const char* activeInterface();
String      statusJson();
String      scanJson();      // blocking WiFi scan (~2-4 s)
String      ethDiagnostics(); // PHY clock / MDIO / register check (also logged to serial)
String      ethLinkTest();    // tries autoneg restart + forced speeds (~15 s, blocking)
}
