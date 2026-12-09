#include "net_manager.h"
#include "config.h"
#include "settings.h"
#include "json_util.h"
#include <ETH.h>
#include <WiFi.h>
#include <DNSServer.h>
#include <ESPmDNS.h>
#include <esp_mac.h>
#include <vector>

namespace {

NetState  g_state = NetState::ETH_WAIT_LINK;
uint32_t  g_stateSince = 0;
String    g_hostname;
String    g_apSsid;
bool      g_apActive = false;
bool      g_mdnsStarted = false;
uint32_t  g_lastStaRetry = 0;
uint32_t  g_lostSince = 0;
DNSServer g_dns;

volatile bool g_ethLink = false;
volatile bool g_ethGotIp = false;

void setState(NetState s) {
  g_state = s;
  g_stateSince = millis();
  g_lostSince = 0;
  Serial.printf("[NET] state -> %s\n", Net::stateName());
}

uint32_t inState() { return millis() - g_stateSince; }

void onNetEvent(arduino_event_id_t event, arduino_event_info_t) {
  switch (event) {
    case ARDUINO_EVENT_ETH_START:
      Serial.println("[ETH] started");
      ETH.setHostname(g_hostname.c_str());
      break;
    case ARDUINO_EVENT_ETH_CONNECTED:
      Serial.println("[ETH] link up");
      g_ethLink = true;
      break;
    case ARDUINO_EVENT_ETH_GOT_IP:
      Serial.printf("[ETH] got IP %s\n", ETH.localIP().toString().c_str());
      g_ethGotIp = true;
      break;
    case ARDUINO_EVENT_ETH_LOST_IP:
      Serial.println("[ETH] lost IP");
      g_ethGotIp = false;
      break;
    case ARDUINO_EVENT_ETH_DISCONNECTED:
      Serial.println("[ETH] link down");
      g_ethLink = false;
      g_ethGotIp = false;
      break;
    case ARDUINO_EVENT_ETH_STOP:
      g_ethLink = false;
      g_ethGotIp = false;
      break;
    case ARDUINO_EVENT_WIFI_STA_GOT_IP:
      Serial.printf("[WIFI] got IP %s\n", WiFi.localIP().toString().c_str());
      break;
    case ARDUINO_EVENT_WIFI_STA_DISCONNECTED:
      Serial.println("[WIFI] STA disconnected");
      break;
    case ARDUINO_EVENT_WIFI_AP_STACONNECTED:
      Serial.println("[AP] client connected");
      break;
    default:
      break;
  }
}

bool hasCreds() { return settings.wifiSsid.length() > 0; }

void startMdns() {
  if (g_mdnsStarted) return;
  if (MDNS.begin(g_hostname.c_str())) {
    MDNS.addService("http", "tcp", 80);
    g_mdnsStarted = true;
    Serial.printf("[MDNS] http://%s.local\n", g_hostname.c_str());
  }
}

void stopAp() {
  if (!g_apActive) return;
  g_dns.stop();
  WiFi.softAPdisconnect(true);
  g_apActive = false;
  Serial.println("[AP] stopped");
}

void startAp() {
  IPAddress ip(AP_IP);
  // Stop background STA reconnects: they hop channels and drop AP clients.
  // Retries are done manually in loop() while nobody uses the AP.
  WiFi.setAutoReconnect(false);
  if (WiFi.getMode() & WIFI_MODE_STA) WiFi.disconnect(false);
  WiFi.mode(hasCreds() ? WIFI_AP_STA : WIFI_AP);
  WiFi.softAPConfig(ip, ip, IPAddress(255, 255, 255, 0));
  const char* pass = strlen(AP_PASSWORD) >= 8 ? AP_PASSWORD : nullptr;
  WiFi.softAP(g_apSsid.c_str(), pass);
  g_dns.setErrorReplyCode(DNSReplyCode::NoError);
  g_dns.start(53, "*", ip);
  g_apActive = true;
  g_lastStaRetry = millis();
  Serial.printf("[AP] '%s' at %s (pass: %s)\n", g_apSsid.c_str(), ip.toString().c_str(), pass ? AP_PASSWORD : "<open>");
  setState(NetState::AP_MODE);
  startMdns();
}

void startWifiOrAp() {
  if (!hasCreds()) {
    Serial.println("[WIFI] no saved credentials -> setup AP");
    startAp();
    return;
  }
  Serial.printf("[WIFI] connecting to '%s'\n", settings.wifiSsid.c_str());
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(settings.wifiSsid.c_str(), settings.wifiPass.c_str());
  setState(NetState::WIFI_CONNECTING);
}

void switchToEthernet() {
  stopAp();
  if (WiFi.getMode() != WIFI_OFF) {
    WiFi.disconnect(true);
    WiFi.mode(WIFI_OFF);
  }
  setState(NetState::ETH_UP);
  startMdns();
}

String ipStr(const IPAddress& ip) { return ip.toString(); }

String macStr(esp_mac_type_t type) {
  uint8_t m[6];
  esp_read_mac(m, type);
  char b[18];
  snprintf(b, sizeof(b), "%02X:%02X:%02X:%02X:%02X:%02X", m[0], m[1], m[2], m[3], m[4], m[5]);
  return b;
}

}  // namespace

namespace Net {

void begin() {
  uint8_t mac[6];
  esp_read_mac(mac, ESP_MAC_WIFI_STA);  // valid even before WiFi is started
  char suffix[8];
  snprintf(suffix, sizeof(suffix), "%02x%02x", mac[4], mac[5]);
  g_hostname = String(HOSTNAME_PREFIX) + "-" + suffix;
  String upper(suffix);
  upper.toUpperCase();
  g_apSsid = String(AP_SSID_PREFIX) + "-" + upper;

  WiFi.onEvent(onNetEvent);
  WiFi.setHostname(g_hostname.c_str());
  WiFi.mode(WIFI_OFF);

  Serial.println("[ETH] starting LAN8720");
  if (!ETH.begin(LOGIX_ETH_PHY_TYPE, LOGIX_ETH_PHY_ADDR, LOGIX_ETH_MDC, LOGIX_ETH_MDIO,
                 LOGIX_ETH_POWER, LOGIX_ETH_CLK_MODE)) {
    Serial.println("[ETH] init failed -> WiFi");
    startWifiOrAp();
    return;
  }
  setState(NetState::ETH_WAIT_LINK);
}

void loop() {
  if (g_apActive) g_dns.processNextRequest();

  // Ethernet always wins, whenever it gets an address.
  if (g_ethGotIp && g_state != NetState::ETH_UP) {
    Serial.println("[NET] ethernet available -> using ethernet");
    switchToEthernet();
    return;
  }

  switch (g_state) {
    case NetState::ETH_WAIT_LINK:
      if (g_ethLink) setState(NetState::ETH_WAIT_IP);
      else if (inState() > ETH_LINK_TIMEOUT_MS) {
        Serial.println("[ETH] no link -> WiFi");
        startWifiOrAp();
      }
      break;

    case NetState::ETH_WAIT_IP:
      if (inState() > ETH_DHCP_TIMEOUT_MS) {
        Serial.println("[ETH] no DHCP lease -> WiFi");
        startWifiOrAp();
      }
      break;

    case NetState::ETH_UP:
      if (!g_ethGotIp) {
        if (!g_lostSince) g_lostSince = millis();
        else if (millis() - g_lostSince > ETH_LOST_GRACE_MS) {
          Serial.println("[ETH] lost -> WiFi");
          startWifiOrAp();
        }
      } else g_lostSince = 0;
      break;

    case NetState::WIFI_CONNECTING:
      if (WiFi.status() == WL_CONNECTED) {
        setState(NetState::WIFI_UP);
        startMdns();
      } else if (inState() > WIFI_CONNECT_TIMEOUT_MS) {
        Serial.println("[WIFI] connect timeout -> setup AP (still retrying)");
        startAp();
      }
      break;

    case NetState::WIFI_UP:
      if (WiFi.status() != WL_CONNECTED) {
        if (!g_lostSince) g_lostSince = millis();
        else if (millis() - g_lostSince > WIFI_LOST_GRACE_MS) setState(NetState::WIFI_CONNECTING);
      } else g_lostSince = 0;
      break;

    case NetState::AP_MODE:
      if (hasCreds()) {
        if (WiFi.status() == WL_CONNECTED) {
          Serial.println("[WIFI] connected -> closing setup AP");
          stopAp();
          WiFi.mode(WIFI_STA);
          WiFi.setAutoReconnect(true);
          setState(NetState::WIFI_UP);
          startMdns();
        } else if (millis() - g_lastStaRetry > AP_STA_RETRY_MS && WiFi.softAPgetStationNum() == 0) {
          // Only retry when nobody is using the AP: a scan/connect hops channels.
          g_lastStaRetry = millis();
          Serial.println("[WIFI] retrying saved network");
          WiFi.begin(settings.wifiSsid.c_str(), settings.wifiPass.c_str());
        }
      }
      break;
  }
}

NetState state() { return g_state; }

const char* stateName() {
  switch (g_state) {
    case NetState::ETH_WAIT_LINK:   return "eth_wait_link";
    case NetState::ETH_WAIT_IP:     return "eth_wait_ip";
    case NetState::ETH_UP:          return "eth_up";
    case NetState::WIFI_CONNECTING: return "wifi_connecting";
    case NetState::WIFI_UP:         return "wifi_up";
    case NetState::AP_MODE:         return "ap_mode";
  }
  return "?";
}

String hostname() { return g_hostname; }
String apSsid() { return g_apSsid; }
bool apActive() { return g_apActive; }
bool ethLink() { return g_ethLink; }
bool ethHasIp() { return g_ethGotIp; }

IPAddress activeIp() {
  if (g_state == NetState::ETH_UP) return ETH.localIP();
  if (WiFi.status() == WL_CONNECTED) return WiFi.localIP();
  if (g_apActive) return WiFi.softAPIP();
  return IPAddress(0, 0, 0, 0);
}

const char* activeInterface() {
  if (g_state == NetState::ETH_UP) return "Ethernet";
  if (g_state == NetState::WIFI_UP) return "WiFi";
  if (g_apActive) return "Access Point";
  return "None";
}

String statusJson() {
  bool staUp = WiFi.status() == WL_CONNECTED;

  JsonObj eth;
  eth.boolean("link", g_ethLink).boolean("hasIp", g_ethGotIp)
     .str("mac", ETH.macAddress());
  if (g_ethGotIp) {
    eth.str("ip", ipStr(ETH.localIP())).str("mask", ipStr(ETH.subnetMask()))
       .str("gateway", ipStr(ETH.gatewayIP())).str("dns", ipStr(ETH.dnsIP()));
  }
  if (g_ethLink) eth.num("speed", ETH.linkSpeed()).boolean("fullDuplex", ETH.fullDuplex());

  JsonObj wifi;
  wifi.boolean("connected", staUp).str("savedSsid", settings.wifiSsid)
      .boolean("hasCredentials", hasCreds()).str("mac", macStr(ESP_MAC_WIFI_STA));
  if (staUp) {
    wifi.str("ssid", WiFi.SSID()).str("ip", ipStr(WiFi.localIP()))
        .str("mask", ipStr(WiFi.subnetMask())).str("gateway", ipStr(WiFi.gatewayIP()))
        .str("dns", ipStr(WiFi.dnsIP())).num("rssi", WiFi.RSSI()).num("channel", WiFi.channel());
  }

  JsonObj ap;
  ap.boolean("active", g_apActive).str("ssid", g_apSsid)
    .boolean("secured", strlen(AP_PASSWORD) >= 8);
  if (g_apActive) ap.str("ip", ipStr(WiFi.softAPIP())).num("clients", WiFi.softAPgetStationNum());

  JsonObj o;
  o.str("state", stateName()).str("interface", activeInterface())
   .str("ip", ipStr(activeIp())).str("hostname", g_hostname)
   .raw("eth", eth.end()).raw("wifi", wifi.end()).raw("ap", ap.end());
  return o.end();
}

String scanJson() {
  if (WiFi.getMode() == WIFI_OFF) WiFi.mode(WIFI_STA);
  int n = WiFi.scanNetworks(false, false);
  String out = "[";
  // De-duplicate SSIDs, keep strongest (results are sorted by RSSI already).
  std::vector<String> seen;
  for (int i = 0; i < n; i++) {
    String ssid = WiFi.SSID(i);
    if (ssid.isEmpty()) continue;
    bool dup = false;
    for (auto& s : seen) if (s == ssid) { dup = true; break; }
    if (dup) continue;
    seen.push_back(ssid);
    JsonObj o;
    o.str("ssid", ssid).num("rssi", WiFi.RSSI(i)).num("channel", WiFi.channel(i))
     .boolean("secure", WiFi.encryptionType(i) != WIFI_AUTH_OPEN);
    if (out.length() > 1) out += ',';
    out += o.end();
  }
  WiFi.scanDelete();
  return out + "]";
}

}  // namespace Net
