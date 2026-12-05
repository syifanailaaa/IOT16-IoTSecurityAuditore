// SmartNodeTarget.ino ESP32 #2 SmartNode Testbed (Target 2-Mode)
// Proyek Akhir IoT 2026 Kelompok 16 IoT Security Auditore
// Simulasi perangkat IoT "Smart Room Monitor" (sensor LDR) dengan
// saklar fisik Mode Rentan (Vulnerable) <-> Mode Aman (Hardened).
// Hanya untuk pengujian di lab sendiri (target whitelist Auditor).
// Board DOIT ESP32 DEVKIT V1 | Core arduino-esp32 2.0.17
// Partisi Huge APP (3MB No OTA) <- WAJIB (BLE + Wi-Fi cukup besar)
#include <Arduino.h>
#include <WiFi.h>
#include "target_config.h"
#include "target_state.h"
#include "target_net.h"
#include "target_ble.h"
#include "target_mqtt.h"

void setup() {
  Serial.begin(115200);
  Serial.setTimeout(50);
  delay(300);
  Serial.println(F("\n===== SmartNode Testbed (ESP32 #2) — Kelompok 16 ====="));

  stateInit(); // baca saklar & flag proteksi
  stateUpdateLeds();
  wifiInitTarget(); // STA + SoftAP
  bleServerInit(); // BLE GATT server

  // Core 0 layanan jaringan | Core 1 sensor & mode (prioritas lebih tinggi)
  xTaskCreatePinnedToCore(taskHttpServer,   "HttpSrv",   6144, NULL, 2, NULL, 0);
  xTaskCreatePinnedToCore(taskTelnetServer, "TelnetSrv", 4096, NULL, 1, NULL, 0);
  xTaskCreatePinnedToCore(taskMqttClient,   "MqttCli",   6144, NULL, 2, NULL, 0);
  xTaskCreatePinnedToCore(taskSensor,       "Sensor",    3072, NULL, 3, NULL, 1);
  xTaskCreatePinnedToCore(taskModeMonitor,  "ModeMon",   3072, NULL, 3, NULL, 1);

  Serial.println(F("[SYS] Semua task berjalan. Ketik HELP di Serial Monitor."));
}

void loop() {
  // Semua pekerjaan dilakukan oleh task FreeRTOS; loop hanya mencetak heap berkala
  static uint32_t last = 0;
  if (millis() - last > 30000) {
    last = millis();
    Serial.printf("[SYS] Mode=%s | Free heap=%u byte | IP=%s\n", modeName(),
                  (unsigned)ESP.getFreeHeap(), WiFi.localIP().toString().c_str());
  }
  vTaskDelay(pdMS_TO_TICKS(1000));
}
