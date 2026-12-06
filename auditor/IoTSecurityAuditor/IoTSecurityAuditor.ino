// IoTSecurityAuditor.ino ESP32 #1 IoT Security Auditore (Auditor)
// Proyek Akhir IoT 2026 Kelompok 16
// Alat audit keamanan IoT PORTABEL & DEFENSIF berbasis FreeRTOS.
// Memeriksa 6 kategori OWASP IoT Top 10 (I1,I2,I3,I6,I7,I9) pada
// perangkat TESTBED milik kelompok sendiri (ESP32 #2) yang lolos
// WHITELIST, menghitung Security Score (0-100), menampilkannya di
// OLED/LED/Buzzer, dan melaporkan ke Node-RED via MQTT.
// ETIKA hanya untuk edukasi & demo pencegahan kerentanan IoT. Semua
// pemeriksaan dibatasi whitelist (lihat auditor_netaudit.cpp).
// Board DOIT ESP32 DEVKIT V1 | Core arduino-esp32 2.0.17
// Partisi Huge APP (3MB No OTA) WAJIB (Wi-Fi + BLE + MQTT)
// Peta task
// Core 1 Coordinator(p3), ButtonHandler(p4), LocalUI(p1)
// Core 0 WiFiNetAudit(p2), BLEAudit(p2), CloudPublisher(p2)
#include <Arduino.h>
#include <WiFi.h>
#include <BLEDevice.h>
#include "auditor_config.h"
#include "auditor_types.h"
#include "auditor_score.h"
#include "auditor_ui.h"
#include "auditor_io.h"
#include "auditor_cloud.h"
#include "auditor_coordinator.h"
#include "auditor_whitelist.h"
#include "auditor_discovery.h"

// Definisi objek global bersama
QueueHandle_t      xFindingQueue = nullptr;
SemaphoreHandle_t  xRadioMutex   = nullptr;
SemaphoreHandle_t  xReportMutex  = nullptr;
SemaphoreHandle_t  xBtnStartSem  = nullptr;
AuditReport_t      g_report;
volatile Phase_t   g_phase = PH_IDLE;
volatile AuditMode_t g_mode = MODE_FULL;
volatile bool      g_muted = false;
volatile bool      g_scanRequested = false;
volatile bool      g_scanTimedOut = false;
volatile bool      g_cancelRequested = false;
volatile bool      g_netUnreachable = false;
volatile bool      g_reportSent = false;
volatile bool      g_discoverRequested = false;
volatile bool      g_discoveryReady = false;
char               g_targetIp[20] = TARGET_IP_FALLBACK;

// Helper nama
const char* owaspName(OwaspCode_t c) {
  switch (c) {
    case OWASP_I1_WEAK_PASS:     return "I1";
    case OWASP_I2_INSECURE_PORT: return "I2";
    case OWASP_I3_INSECURE_API:  return "I3";
    case OWASP_I6_PRIVACY_ISSUE: return "I6";
    case OWASP_I7_INSECURE_XFER: return "I7";
    case OWASP_I9_INSECURE_DEF:  return "I9";
  }
  return "I?";
}
const char* phaseName(Phase_t p) {
  switch (p) {
    case PH_IDLE: return "IDLE";   case PH_WIFI: return "WIFI";
    case PH_PORT: return "PORT";   case PH_HTTP: return "HTTP";
    case PH_MQTT: return "MQTT";   case PH_BLE:  return "BLE";
    case PH_SCORING: return "SCORE"; case PH_DONE: return "DONE";
    case PH_TIMEOUT: return "TIMEOUT"; case PH_DISCOVER: return "DISCOVER";
  }
  return "?";
}

// Diagnosa Wi-Fi tampilkan ALASAN gagal + apakah hotspot terlihat
static volatile uint8_t s_wifiReason = 0; // kode alasan putus terakhir

static const char* wifiReasonText(uint8_t r) {
  switch (r) {
    case 0:   return "belum ada percobaan";
    case 2: case 15: case 204: return "password salah / handshake gagal";
    case 202: return "autentikasi ditolak (password salah atau hotspot WPA3-only)";
    case 201: return "hotspot TIDAK ditemukan (nama beda, mati, atau pita 5 GHz)";
    case 203: return "asosiasi gagal (hotspot penuh / batas perangkat)";
    case 200: return "sinyal hilang (beacon timeout)";
    default:  return "lainnya";
  }
}

static void wifiDiagnose() {
  Serial.printf("[WIFI] Alasan gagal: kode %u = %s\n", s_wifiReason, wifiReasonText(s_wifiReason));
  int n = WiFi.scanNetworks();
  bool found = false;
  Serial.printf("[WIFI] Jaringan 2,4 GHz yang terlihat (%d):\n", n);
  for (int i = 0; i < n; i++) {
    bool same = WiFi.SSID(i) == WIFI_SSID;
    found |= same;
    if (i < 10 || same)
      Serial.printf("   %s '%s'  RSSI %d dBm  ch %d  %s\n", same ? ">>" : "  ", WiFi.SSID(i).c_str(),
                    WiFi.RSSI(i), WiFi.channel(i),
                    WiFi.encryptionType(i) == WIFI_AUTH_WPA3_PSK ? "WPA3 (tidak didukung, ubah ke WPA2)" : "");
  }
  if (!found)
    Serial.printf("[WIFI] '%s' TIDAK terlihat -> nyalakan hotspot, pilih pita 2,4 GHz / "
                  "'Maximize Compatibility' (iPhone), cek huruf besar/kecil nama.\n", WIFI_SSID);
  WiFi.scanDelete();
  WiFi.begin(WIFI_SSID, WIFI_PASS); // lanjut mencoba di background
}

static void connectWifi() {
  WiFi.onEvent([](WiFiEvent_t e, WiFiEventInfo_t info) {
    s_wifiReason = info.wifi_sta_disconnected.reason;
  }, ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  Serial.printf("[WIFI] Menghubungkan ke '%s'", WIFI_SSID);
  for (int i = 0; i < 80 && WiFi.status() != WL_CONNECTED; i++) { delay(250); Serial.print('.'); }
  Serial.println();
  if (WiFi.status() == WL_CONNECTED) {
    Serial.printf("[WIFI] Auditor IP: %s\n", WiFi.localIP().toString().c_str());
  } else {
    Serial.println(F("[WIFI] Belum konek (audit MQTT/HTTP akan terbatas)"));
    wifiDiagnose();
  }
}

void setup() {
  Serial.begin(115200);
  delay(300);
  Serial.println(F("\n===== IoT Security Auditore (ESP32 #1) — Kelompok 16 ====="));
  Serial.println(F("Mode DEFENSIF/EDUKASI — hanya audit testbed sendiri (whitelist)."));

  // objek sinkronisasi (Modul 3 & 4)
  xFindingQueue = xQueueCreate(16, sizeof(AuditFinding_t));
  xRadioMutex   = xSemaphoreCreateMutex();
  xReportMutex  = xSemaphoreCreateMutex();
  xBtnStartSem  = xSemaphoreCreateBinary();
  if (!xFindingQueue || !xRadioMutex || !xReportMutex || !xBtnStartSem) {
    Serial.println(F("[FATAL] Gagal alokasi objek RTOS, restart..."));
    delay(1000); ESP.restart();
  }

  wlInit(); // muat daftar izin audit (whitelist) dari NVS
  discReset();
  reportReset();
  uiInit();
  ioInit();
  connectWifi();
  BLEDevice::init(""); // inisialisasi stack BLE untuk scanner/client

  // buat task (Modul 1 & 2 dual-core pinning + prioritas)
  xTaskCreatePinnedToCore(taskAuditCoordinator, "Coord",   6144, NULL, 3, &hCoordinator, 1);
  xTaskCreatePinnedToCore(taskButtonHandler,    "Button",  2048, NULL, 4, NULL,          1);
  xTaskCreatePinnedToCore(taskLocalUI,          "UI",      3072, NULL, 1, NULL,          1);
  xTaskCreatePinnedToCore(taskWiFiNetAudit,     "NetAud",  8192, NULL, 2, &hWiFiAudit,   0);
  xTaskCreatePinnedToCore(taskBLEAudit,         "BleAud",  8192, NULL, 2, &hBleAudit,    0);
  xTaskCreatePinnedToCore(taskCloudPublisher,   "Cloud",   6144, NULL, 2, NULL,          0);

  Serial.println(F("[SYS] Siap. Tekan tombol START (GPIO4) atau kirim perintah via Node-RED."));
}

void loop() {
  static uint32_t last = 0;
  if (millis() - last > 30000) {
    last = millis();
    Serial.printf("[SYS] Fase=%s Mode=%s Heap=%u MQTT=%s\n", phaseName(g_phase),
                  g_mode == MODE_FULL ? "FULL" : "BLE", (unsigned)ESP.getFreeHeap(),
                  cloudConnected() ? "ON" : "off");
  }
  vTaskDelay(pdMS_TO_TICKS(1000));
}
