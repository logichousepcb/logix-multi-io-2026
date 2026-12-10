#pragma once
// ---------------------------------------------------------------------------
// Logix Multi IO 2026 - scratch built firmware : compile-time configuration
// ---------------------------------------------------------------------------
#include <ETH.h>

#define FW_NAME     "Logix Multi IO"

// Logix device family (LogixDIY Home Assistant integration): GET /api/info, mDNS
// _logix._tcp and the retained MQTT message logix/discovery/<id>.
#define LOGIX_MODEL        "logixmultiio"
#define LOGIX_DEVICE_NAME  "Logix MultiIO"
#define LOGIX_API_VERSION  1
// Semantic version: bump here, add a CHANGELOG.md entry, then tag the commit "vX.Y.Z".
#define FW_VERSION  "0.9.0"
#ifndef FW_GIT_REV                  // injected by scripts/version.py (git describe)
#define FW_GIT_REV  "unknown"
#endif

// Hostname / AP name get "-xxxx" (last 2 MAC bytes) appended.
#define HOSTNAME_PREFIX "logix-multiio"
#define AP_SSID_PREFIX  "Logix-MultiIO"
#define AP_PASSWORD     "logix1234"     // min 8 chars, or "" for an open AP
#define AP_IP           192, 168, 4, 1

// ---- WT32-ETH01 Ethernet (LAN8720) ----------------------------------------
#define LOGIX_ETH_PHY_TYPE  ETH_PHY_LAN8720
#define LOGIX_ETH_PHY_ADDR  1
#define LOGIX_ETH_MDC       23
#define LOGIX_ETH_MDIO      18
#define LOGIX_ETH_POWER     16                  // PHY enable / oscillator enable
#define LOGIX_ETH_CLK_MODE  ETH_CLOCK_GPIO0_IN  // 50 MHz clock from PHY on GPIO0

// ---- Network timing (ms) ----------------------------------------------------
#define ETH_LINK_TIMEOUT_MS     5000   // wait this long for a cable link at boot
#define ETH_DHCP_TIMEOUT_MS     15000  // link is up, wait this long for an IP
#define ETH_LOST_GRACE_MS       5000   // ethernet lost -> fall back after this
#define WIFI_CONNECT_TIMEOUT_MS 20000  // STA connect attempt before opening AP
#define WIFI_LOST_GRACE_MS      15000  // STA lost -> treat as connecting again
#define AP_STA_RETRY_MS         60000  // in AP mode, retry saved WiFi this often (only when no AP clients)

// ---- I2C defaults (changeable from the web UI) ----------------------------
#define I2C_DEFAULT_SDA   33
#define I2C_DEFAULT_SCL   32
#define I2C_DEFAULT_FREQ  100000

// ---- SPI TFT defaults (see PINOUT.md, changeable from the web UI) ----------
// Note: SCLK 33 is also the default I2C SDA - move I2C when using a TFT.
#define TFT_DEFAULT_CS    5
#define TFT_DEFAULT_DC    4
#define TFT_DEFAULT_RST   2
#define TFT_DEFAULT_MOSI  17
#define TFT_DEFAULT_SCLK  33
