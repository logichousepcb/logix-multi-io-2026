#include "net_manager.h"
#include "config.h"
#include "settings.h"
#include "json_util.h"
#include <ETH.h>
#include <WiFi.h>
#include <DNSServer.h>
#include <ESPmDNS.h>
#include <esp_mac.h>
#include <esp_eth.h>
#include <soc/gpio_reg.h>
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

// ---- Ethernet diagnostics -----------------------------------------------------
bool g_ethStarted = false;

bool readPhy(uint32_t reg, uint32_t& v) {
  v = 0xFFFF;
  esp_eth_phy_reg_rw_data_t d = {reg, &v};
  return g_ethStarted && esp_eth_ioctl(ETH.handle(), ETH_CMD_READ_PHY_REG, &d) == ESP_OK;
}

String hex4(uint32_t v) {
  char b[8];
  snprintf(b, sizeof(b), "0x%04X", (unsigned)(v & 0xFFFF));
  return b;
}

// Sample GPIO0 n times; returns the number of 0/1 changes (a running 50 MHz clock
// gives hundreds, a dead oscillator 0). ones = samples that read high.
uint32_t sampleClock(uint32_t n, uint32_t& ones) {
  uint32_t toggles = 0, last = REG_READ(GPIO_IN_REG) & 1;
  ones = 0;
  for (uint32_t i = 0; i < n; i++) {
    uint32_t b = REG_READ(GPIO_IN_REG) & 1;
    ones += b;
    toggles += b != last;
    last = b;
  }
  return toggles;
}

// Checks, in order, what the LAN8720 needs: oscillator enable (GPIO16), 50 MHz
// clock on GPIO0, the PHY answering on MDIO, and its link status registers.
String ethDiagnose(bool log) {
  // 1. Oscillator enable pin (driven by the ETH driver as PHY "power/reset").
  uint32_t outReg = REG_READ(GPIO_OUT_REG), inReg = REG_READ(GPIO_IN_REG);
  bool pwrOut = outReg >> LOGIX_ETH_POWER & 1;
  bool pwrIn = inReg >> LOGIX_ETH_POWER & 1;

  // 2. 50 MHz reference clock on GPIO0: sample the pad, a running clock gives a mix of 0/1.
  //    Informational only: once the EMAC owns GPIO0 a running clock can still read as a
  //    constant level, so this is not used for the verdict.
  const uint32_t N = 2000;
  uint32_t ones = 0, toggles = sampleClock(N, ones);
  bool clockOk = toggles > 20;

  // 3. PHY registers at the configured address.
  uint32_t bmcr, bmsr, id1, id2, scsr, mcsr;
  bool mdioOk = readPhy(0x00, bmcr) & readPhy(0x01, bmsr) & readPhy(0x02, id1) & readPhy(0x03, id2);
  readPhy(0x1F, scsr);   // LAN8720 special control/status (speed indication)
  readPhy(0x11, mcsr);   // mode control/status (energy detect, power-down)
  uint32_t anar, anlpar, aner, smr, secr, scsir, isr;
  readPhy(0x04, anar);   // auto-negotiation advertisement (what we offer)
  readPhy(0x05, anlpar); // link partner ability (what the switch offered)
  readPhy(0x06, aner);   // auto-negotiation expansion
  readPhy(0x12, smr);    // special modes: MODE[7:5] straps, PHYAD[4:0]
  readPhy(0x1A, secr);   // symbol error counter
  readPhy(0x1B, scsir);  // special control/status indication (auto-MDIX)
  readPhy(0x1D, isr);    // interrupt source flags
  bool phyFound = mdioOk && id1 == 0x0007 && (id2 & 0xFFF0) == 0xC0F0;

  // 4. If not found, look at every PHY address (strapping may have moved it).
  String others = "[";
  if (!phyFound && g_ethStarted) {
    for (uint32_t a = 0; a < 32; a++) {
      if (a == LOGIX_ETH_PHY_ADDR) continue;
      uint32_t addr = a;
      if (esp_eth_ioctl(ETH.handle(), ETH_CMD_S_PHY_ADDR, &addr) != ESP_OK) break;
      uint32_t v1, v2;
      if (readPhy(0x02, v1) && readPhy(0x03, v2) && v1 != 0xFFFF && v1 != 0x0000) {
        if (others.length() > 1) others += ',';
        others += JsonObj().num("addr", a).str("id1", hex4(v1)).str("id2", hex4(v2)).end();
      }
    }
    uint32_t addr = LOGIX_ETH_PHY_ADDR;
    esp_eth_ioctl(ETH.handle(), ETH_CMD_S_PHY_ADDR, &addr);
  }
  others += "]";

  bool linkUp = phyFound && (bmsr & 0x0004);
  String verdict;
  if (!g_ethStarted) verdict = "Ethernet driver did not start";
  else if (!pwrOut) verdict = "PHY oscillator enable (GPIO" + String(LOGIX_ETH_POWER) + ") is LOW - oscillator is off";
  else if (!phyFound && others.length() > 2) verdict = "PHY answers on a different MDIO address than " + String(LOGIX_ETH_PHY_ADDR);
  else if (!phyFound) verdict = "PHY does not answer on MDIO (PHY power / clock / reset / MDC-MDIO fault)";
  else if (bmcr & 0x0800) verdict = "PHY is in power-down mode (BMCR bit 11)";
  else if (bmcr & 0x0400) verdict = "PHY is isolated (BMCR bit 10)";
  else if (!linkUp) verdict = "PHY OK, no link from the cable / switch side";
  else verdict = "PHY OK, link up";

  JsonObj o;
  o.str("verdict", verdict).boolean("driverStarted", g_ethStarted)
   .num("powerPin", LOGIX_ETH_POWER).boolean("powerPinOut", pwrOut).boolean("powerPinIn", pwrIn)
   .boolean("clockRunning", clockOk).num("clockSamples", N).num("clockHigh", ones).num("clockToggles", toggles)
   .num("phyAddr", LOGIX_ETH_PHY_ADDR).boolean("mdioOk", mdioOk).boolean("phyFound", phyFound)
   .str("bmcr", hex4(bmcr)).str("bmsr", hex4(bmsr)).str("phyId1", hex4(id1)).str("phyId2", hex4(id2))
   .str("modeCtrlStatus", hex4(mcsr)).str("specialCtrlStatus", hex4(scsr))
   .boolean("linkUp", linkUp).boolean("autonegComplete", phyFound && (bmsr & 0x0020))
   .boolean("energyDetected", phyFound && (mcsr & 0x0002)).boolean("driverLink", g_ethLink)
   .str("anar", hex4(anar)).str("anlpar", hex4(anlpar)).str("aner", hex4(aner)).str("specialModes", hex4(smr))
   .num("strapMode", smr >> 5 & 7).num("strapPhyAddr", smr & 0x1F).num("symbolErrors", secr & 0xFFFF)
   .str("specialCtrlInd", hex4(scsir)).str("intSource", hex4(isr))
   .raw("otherPhys", others);
  String j = o.end();
  if (log) {
    Serial.printf("[ETHDIAG] %s\n", verdict.c_str());
    Serial.printf("[ETHDIAG] GPIO%d out=%d in=%d | GPIO0 clock toggles %u/%u (high %u) | MDIO %s\n", LOGIX_ETH_POWER,
                  pwrOut, pwrIn, (unsigned)toggles, (unsigned)N, (unsigned)ones, mdioOk ? "ok" : "FAILED");
    Serial.printf("[ETHDIAG] PHY@%d BMCR=%s BMSR=%s ID=%s/%s MCSR=%s SCSR=%s others=%s\n", LOGIX_ETH_PHY_ADDR,
                  hex4(bmcr).c_str(), hex4(bmsr).c_str(), hex4(id1).c_str(), hex4(id2).c_str(), hex4(mcsr).c_str(),
                  hex4(scsr).c_str(), others.c_str());
    Serial.printf("[ETHDIAG] ANAR=%s ANLPAR=%s ANER=%s SMR=%s (MODE=%u PHYAD=%u) SYMERR=%u SCSIR=%s ISR=%s\n",
                  hex4(anar).c_str(), hex4(anlpar).c_str(), hex4(aner).c_str(), hex4(smr).c_str(),
                  (unsigned)(smr >> 5 & 7), (unsigned)(smr & 0x1F), (unsigned)(secr & 0xFFFF), hex4(scsir).c_str(),
                  hex4(isr).c_str());
  }
  return j;
}

void startMdns() {
  if (g_mdnsStarted) return;
  if (MDNS.begin(g_hostname.c_str())) {
    MDNS.addService("http", "tcp", 80);
    // Logix device family: lets the LogixDIY Home Assistant integration discover the board.
    MDNS.addService("logix", "tcp", 80);
    MDNS.addServiceTxt("logix", "tcp", "id", Net::deviceId().c_str());
    MDNS.addServiceTxt("logix", "tcp", "model", LOGIX_MODEL);
    MDNS.addServiceTxt("logix", "tcp", "api", String(LOGIX_API_VERSION).c_str());
    MDNS.addServiceTxt("logix", "tcp", "fw", FW_VERSION);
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

String deviceId() {
  uint8_t m[6];
  esp_read_mac(m, ESP_MAC_WIFI_STA);
  char b[13];
  snprintf(b, sizeof(b), "%02x%02x%02x%02x%02x%02x", m[0], m[1], m[2], m[3], m[4], m[5]);
  return b;
}

String macAddress() { return macStr(ESP_MAC_WIFI_STA); }

int wifiRssi() { return WiFi.status() == WL_CONNECTED ? WiFi.RSSI() : 0; }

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
    ethDiagnose(true);
    startWifiOrAp();
    return;
  }
  g_ethStarted = true;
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
        ethDiagnose(true);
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

String ethDiagnostics() { return ethDiagnose(true); }

// Tries to get a link with different PHY settings (blocking, ~15 s), then
// returns to auto-negotiation. Shows whether the PHY can link in any mode.
String ethLinkTest() {
  struct Mode { const char* name; uint32_t bmcr; };
  const Mode modes[] = {
    {"autoneg restart", 0x1200},       // AN enable + restart AN
    {"forced 100M full", 0x2100},      // speed 100, full duplex, no AN
    {"forced 100M half", 0x2000},
    {"forced 10M half", 0x0000},
  };
  String results = "[";
  for (const Mode& m : modes) {
    uint32_t v = m.bmcr;
    esp_eth_phy_reg_rw_data_t d = {0x00, &v};
    bool wrote = g_ethStarted && esp_eth_ioctl(ETH.handle(), ETH_CMD_WRITE_PHY_REG, &d) == ESP_OK;
    uint32_t bmsr = 0, anlpar = 0, start = millis();
    bool link = false;
    while (wrote && millis() - start < 3500) {
      delay(250);
      readPhy(0x01, bmsr);
      readPhy(0x01, bmsr);   // link bit is latched-low: read twice for the current state
      if (bmsr & 0x0004) { link = true; break; }
    }
    readPhy(0x05, anlpar);
    Serial.printf("[ETHTEST] %-18s write=%d link=%d BMSR=%s ANLPAR=%s (%lu ms)\n", m.name, wrote, link,
                  hex4(bmsr).c_str(), hex4(anlpar).c_str(), (unsigned long)(millis() - start));
    if (results.length() > 1) results += ',';
    results += JsonObj().str("mode", m.name).boolean("written", wrote).boolean("link", link)
                   .str("bmsr", hex4(bmsr)).str("anlpar", hex4(anlpar)).num("ms", millis() - start).end();
    if (link) break;
  }
  uint32_t v = 0x1200;   // back to auto-negotiation
  esp_eth_phy_reg_rw_data_t d = {0x00, &v};
  if (g_ethStarted) esp_eth_ioctl(ETH.handle(), ETH_CMD_WRITE_PHY_REG, &d);
  return JsonObj().raw("results", results + "]").raw("diagnostics", ethDiagnose(false)).end();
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
