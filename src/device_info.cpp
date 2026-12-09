#include "device_info.h"
#include "config.h"
#include "json_util.h"
#include <esp_chip_info.h>
#include <esp_system.h>
#include <esp_mac.h>
#include <esp_idf_version.h>

namespace {

const char* resetReason() {
  switch (esp_reset_reason()) {
    case ESP_RST_POWERON:   return "Power on";
    case ESP_RST_EXT:       return "External pin";
    case ESP_RST_SW:        return "Software restart";
    case ESP_RST_PANIC:     return "Exception / panic";
    case ESP_RST_INT_WDT:   return "Interrupt watchdog";
    case ESP_RST_TASK_WDT:  return "Task watchdog";
    case ESP_RST_WDT:       return "Other watchdog";
    case ESP_RST_DEEPSLEEP: return "Wake from deep sleep";
    case ESP_RST_BROWNOUT:  return "Brownout";
    case ESP_RST_SDIO:      return "SDIO";
    default:                return "Unknown";
  }
}

const char* flashMode() {
  switch (ESP.getFlashChipMode()) {
    case FM_QIO:  return "QIO";
    case FM_QOUT: return "QOUT";
    case FM_DIO:  return "DIO";
    case FM_DOUT: return "DOUT";
    case FM_FAST_READ: return "FAST_READ";
    case FM_SLOW_READ: return "SLOW_READ";
    default: return "Unknown";
  }
}

String macStr(esp_mac_type_t t) {
  uint8_t m[6];
  esp_read_mac(m, t);
  char b[18];
  snprintf(b, sizeof(b), "%02X:%02X:%02X:%02X:%02X:%02X", m[0], m[1], m[2], m[3], m[4], m[5]);
  return b;
}

}  // namespace

namespace DeviceInfo {

String uptimeString() {
  uint64_t s = esp_timer_get_time() / 1000000ULL;
  char b[32];
  snprintf(b, sizeof(b), "%ud %02u:%02u:%02u", (unsigned)(s / 86400), (unsigned)(s / 3600 % 24),
           (unsigned)(s / 60 % 60), (unsigned)(s % 60));
  return b;
}

String json() {
  esp_chip_info_t ci;
  esp_chip_info(&ci);

  String features;
  if (ci.features & CHIP_FEATURE_WIFI_BGN) features += "WiFi b/g/n, ";
  if (ci.features & CHIP_FEATURE_BT)       features += "Bluetooth Classic, ";
  if (ci.features & CHIP_FEATURE_BLE)      features += "BLE, ";
  if (ci.features & CHIP_FEATURE_EMB_FLASH) features += "Embedded flash, ";
  if (ci.features & CHIP_FEATURE_EMB_PSRAM) features += "Embedded PSRAM, ";
  if (features.endsWith(", ")) features.remove(features.length() - 2);

  uint64_t chipId = ESP.getEfuseMac();
  char chipIdStr[20];
  snprintf(chipIdStr, sizeof(chipIdStr), "%04X%08X", (uint16_t)(chipId >> 32), (uint32_t)chipId);

  JsonObj o;
  o.str("fwName", FW_NAME).str("fwVersion", FW_VERSION).str("gitRev", FW_GIT_REV)
   .str("buildDate", String(__DATE__) + " " + __TIME__)
   .str("chipModel", ESP.getChipModel()).num("chipRevision", ESP.getChipRevision())
   .num("cores", ci.cores).num("cpuMHz", ESP.getCpuFreqMHz()).str("features", features)
   .str("chipId", chipIdStr)
   .str("macWifiSta", macStr(ESP_MAC_WIFI_STA)).str("macWifiAp", macStr(ESP_MAC_WIFI_SOFTAP))
   .str("macEth", macStr(ESP_MAC_ETH)).str("macBt", macStr(ESP_MAC_BT))
   .num("flashSize", ESP.getFlashChipSize()).num("flashSpeed", ESP.getFlashChipSpeed())
   .str("flashMode", flashMode())
   .num("psramSize", ESP.getPsramSize()).num("psramFree", ESP.getFreePsram())
   .num("heapSize", ESP.getHeapSize()).num("heapFree", ESP.getFreeHeap())
   .num("heapMin", ESP.getMinFreeHeap()).num("heapMaxAlloc", ESP.getMaxAllocHeap())
   .num("sketchSize", ESP.getSketchSize()).num("sketchFree", ESP.getFreeSketchSpace())
   .str("sketchMd5", ESP.getSketchMD5())
   .str("sdkVersion", ESP.getSdkVersion()).str("idfVersion", esp_get_idf_version())
   .str("arduinoVersion", ESP_ARDUINO_VERSION_STR)
   .flt("tempC", temperatureRead(), 1)
   .str("resetReason", resetReason())
   .unum("uptimeSec", esp_timer_get_time() / 1000000ULL).str("uptime", uptimeString());
  return o.end();
}

}  // namespace DeviceInfo
