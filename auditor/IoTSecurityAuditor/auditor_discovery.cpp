// auditor_discovery.cpp Implementasi pemindaian pasif
// Sumber data (semua pasif, hanya membaca siaran perangkat)
// - Wi-Fi WiFi.scanNetworks() -> SSID, RSSI, enkripsi (OPEN?)
// - mDNS query _services._dns-sd lokal -> hostname + IP perangkat
// - BLE diisi dari fase BLE (auditBle) via discAddBle()
// Tidak ada koneksi/login/probe di modul ini. Daftar hasil dipakai UI &
// dipublish ke Node-RED agar operator memilih target yang diizinkan.
#include <WiFi.h>
#include <ESPmDNS.h>
#include "auditor_whitelist.h"
#include "auditor_discovery.h"
#include "auditor_config.h"

static DiscDevice_t s_dev[DISC_MAX];
static uint8_t      s_count = 0;

void discReset() { s_count = 0; }
uint8_t discCount() { return s_count; }
const DiscDevice_t* discGet(uint8_t idx) { return (idx < s_count) ? &s_dev[idx] : nullptr; }

static bool looksDefaultName(const String& s) {
  // Pola nama bawaan pabrik yang umum pada perangkat IoT
  static const char* pat[] = { "ESP_", "ESP32", "SmartNode_Default", "IoT", "Tuya",
                               "Sonoff", "Shelly", "SmartLife", "_Default", "Setup" };
  for (auto p : pat) if (s.indexOf(p) >= 0) return true;
  return false;
}

static bool addDev(uint8_t src, const char* name, const char* ip, int rssi,
                   bool openDefault, bool known) {
  if (s_count >= DISC_MAX) return false;
  // hindari duplikat berdasar nama+sumber
  for (uint8_t i = 0; i < s_count; i++)
    if (s_dev[i].source == src && strncmp(s_dev[i].name, name, sizeof(s_dev[i].name)) == 0)
      return false;
  DiscDevice_t& d = s_dev[s_count];
  d.source = src;
  strncpy(d.name, name ? name : "", sizeof(d.name) - 1); d.name[sizeof(d.name) - 1] = '\0';
  strncpy(d.ip, ip ? ip : "", sizeof(d.ip) - 1);         d.ip[sizeof(d.ip) - 1] = '\0';
  d.rssi = (int16_t)rssi;
  d.openOrDefault = openDefault;
  d.isKnownTarget = known;
  s_count++;
  return true;
}

uint8_t discAddBle(const char* name, int rssi, bool known) {
  addDev(SRC_BLE, (name && name[0]) ? name : "(BLE tanpa nama)", "", rssi,
         looksDefaultName(String(name ? name : "")), known);
  return s_count;
}

// mDNS cari host yang mengiklankan layanan umum (http/arduino/mqtt), ambil IP-nya
static void scanMdns() {
  if (!MDNS.begin("auditore-scan")) return;
  static const char* svc[] = { "http", "arduino", "mqtt", "workstation" };
  for (auto s : svc) {
    int n = MDNS.queryService(s, "tcp");
    for (int i = 0; i < n && s_count < DISC_MAX; i++) {
      String host = MDNS.hostname(i);
      IPAddress addr = MDNS.IP(i);
      char ipbuf[WL_IP_LEN];
      snprintf(ipbuf, sizeof(ipbuf), "%s", addr.toString().c_str());
      bool known = host.startsWith("smartnode") || host.startsWith("SmartNode");
      addDev(SRC_MDNS, host.length() ? host.c_str() : ipbuf, ipbuf, 0,
             looksDefaultName(host), known);
    }
  }
  MDNS.end();
}

uint8_t discRun() {
  // Wi-Fi pasif daftar AP yang terlihat
  int n = WiFi.scanNetworks(false, false, false, 250);
  for (int i = 0; i < n && s_count < DISC_MAX; i++) {
    String ssid = WiFi.SSID(i);
    if (ssid.length() == 0) continue; // sembunyikan AP tanpa nama
    bool open = (WiFi.encryptionType(i) == WIFI_AUTH_OPEN);
    bool known = (ssid == TARGET_SSID_VULN || ssid == TARGET_SSID_SECURE);
    addDev(SRC_WIFI, ssid.c_str(), "", WiFi.RSSI(i),
           open || looksDefaultName(ssid), known);
  }
  WiFi.scanDelete();

  // mDNS perangkat di LAN yang mengiklankan layanan
  if (WiFi.status() == WL_CONNECTED) scanMdns();

  Serial.printf("[DISC] Ditemukan %u perangkat (pasif)\n", s_count);
  return s_count;
}
