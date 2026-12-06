// auditor_coordinator.cpp Koordinator & task pekerja audit
// Pola kerja (gabungan beberapa modul FreeRTOS)
// - Modul 2 task pekerja dibuat lalu di-suspend; koordinator resume
// saat fasenya tiba, pekerja suspend diri setelah selesai.
// - Modul 3 tiap temuan dikirim via xFindingQueue, lalu di-drain
// koordinator ke g_report.
// - Modul 4 xRadioMutex menjamin fase Wi-Fi dan BLE tidak memakai
// radio 2.4 GHz bersamaan (urutan lock konsisten + timeout).
// - Modul 5 xScanTimeoutTimer membatasi durasi pemindaian.
// Urutan fase (Mode FULL) Wi-Fi -> Port -> HTTP(I1+I3) -> MQTT -> BLE.
// Mode BLE-ONLY hanya menjalankan fase BLE (I6, I7).
#include <WiFi.h>
#include "auditor_coordinator.h"
#include "auditor_netaudit.h"
#include "auditor_bleaudit.h"
#include "auditor_score.h"
#include "auditor_ui.h"
#include "auditor_io.h"
#include "auditor_cloud.h"
#include "auditor_config.h"
#include "auditor_discovery.h"
#include "auditor_whitelist.h"

TaskHandle_t hWiFiAudit = nullptr;
TaskHandle_t hBleAudit = nullptr;
TaskHandle_t hCoordinator = nullptr;

// Kosongkan queue temuan ke laporan
static void drainQueue() {
  AuditFinding_t f;
  while (xQueueReceive(xFindingQueue, &f, 0) == pdTRUE) reportApplyFinding(f);
}

// Task pekerja audit jaringan (Core 0). Menunggu notifikasi dari
// koordinator, menjalankan fase Wi-Fi hingga MQTT, lalu suspend diri.
void taskWiFiNetAudit(void* pv) {
  vTaskSuspend(NULL); // mulai dalam keadaan suspend
  for (;;) {
    g_phase = PH_WIFI;   auditWifiDefaults();   drainQueue();
    if (g_scanTimedOut) goto done;
    g_phase = PH_PORT;   auditOpenPorts();       drainQueue();
    if (g_scanTimedOut) goto done;
    g_phase = PH_HTTP;   auditHttpAuthAndApi();  drainQueue();
    if (g_scanTimedOut) goto done;
    g_phase = PH_MQTT;   auditMqttPlaintext();   drainQueue();
  done:
    xTaskNotifyGive(hCoordinator); // beri tahu koordinator selesai
    vTaskSuspend(NULL); // tunggu putaran berikutnya
  }
}

// Task pekerja audit BLE (Core 0).
void taskBLEAudit(void* pv) {
  vTaskSuspend(NULL);
  for (;;) {
    g_phase = PH_BLE;
    auditBle();
    drainQueue();
    xTaskNotifyGive(hCoordinator);
    vTaskSuspend(NULL);
  }
}

// Guard reachability cek station target benar online sebelum fase jaringan.
// Tanpa ini, target yang sedang reboot (habis pindah saklar) tak terjangkau
// lalu tiap kategori dinilai PASS -> skor 100 SECURE palsu. TCP connect ke IP
// target (port 80 dilayani di kedua mode) jadi penanda station sudah online.
static bool targetNetReachable() {
  if (g_targetIp[0] == '\0' || strcmp(g_targetIp, "0.0.0.0") == 0) return false;
  for (size_t i = 0; i < AUDIT_PORTS_COUNT; i++) {
    WiFiClient c;
    if (c.connect(g_targetIp, AUDIT_PORTS[i], CONNECT_TIMEOUT_MS)) { c.stop(); return true; }
    vTaskDelay(pdMS_TO_TICKS(20));
  }
  return false;
}

// Jalankan satu fase pekerja resume task lalu tunggu notifikasi / timeout
static bool runWorker(TaskHandle_t worker) {
  // ambil mutex radio agar hanya satu pengguna 2.4 GHz
  if (xSemaphoreTake(xRadioMutex, pdMS_TO_TICKS(SCAN_TIMEOUT_MS + 2000)) != pdTRUE) return false;
  vTaskResume(worker);
  // tunggu pekerja memberi notifikasi (atau timeout sebagai pengaman)
  uint32_t got = ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(SCAN_TIMEOUT_MS + 3000));
  xSemaphoreGive(xRadioMutex);
  return got > 0;
}

// Koordinator (Core 1)
void taskAuditCoordinator(void* pv) {
  for (;;) {
    // Discovery pasif (perintah DISCOVER dari Node-RED)
    if (g_discoverRequested) {
      g_discoverRequested = false;
      kickIdleTimer();
      Serial.println(F("\n===== DISCOVERY (pemindaian pasif) ====="));
      g_phase = PH_DISCOVER;
      discReset();
      if (xSemaphoreTake(xRadioMutex, pdMS_TO_TICKS(SCAN_TIMEOUT_MS)) == pdTRUE) {
        discRun(); // Wi-Fi + mDNS (pasif)
        bleDiscover(); // BLE advertising (pasif)
        xSemaphoreGive(xRadioMutex);
      }
      g_discoveryReady = true; // beri tahu task cloud untuk publish daftar
      g_phase = PH_IDLE;
      kickIdleTimer();
      continue;
    }

    // tunggu pemicu tombol Start (semaphore) atau perintah remote
    bool triggered = (xSemaphoreTake(xBtnStartSem, pdMS_TO_TICKS(100)) == pdTRUE);
    if (!triggered && g_scanRequested) { g_scanRequested = false; triggered = true; }
    if (!triggered) continue;

    kickIdleTimer();
    Serial.printf("\n===== MULAI AUDIT (Mode %s) =====\n",
                  g_mode == MODE_FULL ? "FULL" : "BLE-ONLY");
    uint32_t t0 = millis();
    g_cancelRequested = false;
    g_netUnreachable = false;
    g_reportSent = false;
    reportReset();
    startScanTimeout();

    if (g_mode == MODE_FULL) {
      if (!targetNetReachable()) {
        g_netUnreachable = true;
        Serial.println(F("[COORD] Target tak terjangkau di jaringan, fase WiFi/HTTP/MQTT dilewati"));
      } else if (!runWorker(hWiFiAudit)) {
        Serial.println(F("[COORD] Fase jaringan timeout/terlewati"));
      }
    }
    // Fase BLE selalu dijalankan (FULL maupun BLE-ONLY)
    if (!g_scanTimedOut) {
      if (!runWorker(hBleAudit))
        Serial.println(F("[COORD] Fase BLE timeout/terlewati"));
    }

    stopScanTimeout();
    if (g_cancelRequested) { // dibatalkan tombol START
      drainQueue();
      g_phase = PH_IDLE;
      xSemaphoreTake(xBtnStartSem, 0); // buang tekanan tombol sisa
      Serial.println(F("===== AUDIT DIBATALKAN (tombol START) ====="));
      kickIdleTimer();
      continue;
    }
    g_phase = PH_SCORING;
    drainQueue();

    xSemaphoreTake(xReportMutex, portMAX_DELAY);
    g_report.durationMs = millis() - t0;
    xSemaphoreGive(xReportMutex);
    uint8_t score = reportComputeScore();

    if (g_netUnreachable) {
      // Jaringan tak diuji, jangan laporkan sebagai SECURE
      xSemaphoreTake(xReportMutex, portMAX_DELAY);
      g_report.risk = "TAK TERJANGKAU";
      xSemaphoreGive(xReportMutex);
      g_phase = PH_TIMEOUT;
      Serial.printf("===== AUDIT TIDAK LENGKAP: target offline, hanya BLE diuji (%ums) =====\n",
                    (unsigned)(millis() - t0));
    } else {
      g_phase = g_scanTimedOut ? PH_TIMEOUT : PH_DONE;
      Serial.printf("===== AUDIT SELESAI: Skor %d/100 (%s) dalam %ums =====\n",
                    score, riskLabel(score), (unsigned)(millis() - t0));
      buzzerPattern(score); // pola bunyi sesuai risiko (LED diatur task UI)
    }
    // Laporan dikirim taskCloudPublisher saat fase DONE/TIMEOUT terdeteksi, supaya
    // client MQTT hanya dipakai dari satu task (PubSubClient tidak thread-safe).
    kickIdleTimer();
  }
}
