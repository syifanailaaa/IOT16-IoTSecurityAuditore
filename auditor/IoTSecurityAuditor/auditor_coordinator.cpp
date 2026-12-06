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
// Hotspot HP kadang menjatuhkan SYN pertama, jadi dicoba 3 putaran.
static bool targetNetReachable() {
  if (g_targetIp[0] == '\0' || strcmp(g_targetIp, "0.0.0.0") == 0) return false;
  for (int round = 0; round < 3 && !g_cancelRequested; round++) {
    for (size_t i = 0; i < AUDIT_PORTS_COUNT; i++) {
      WiFiClient c;
      if (c.connect(g_targetIp, AUDIT_PORTS[i], CONNECT_TIMEOUT_MS)) { c.stop(); return true; }
      vTaskDelay(pdMS_TO_TICKS(20));
    }
    vTaskDelay(pdMS_TO_TICKS(500));
  }
  return false;
}

// Jalankan satu fase pekerja dengan batas waktu fase sendiri.
// Mutex radio baru dilepas setelah pekerja benar-benar selesai, agar fase
// berikutnya atau audit baru tidak memakai radio bersamaan dengan pekerja lama.
static bool runWorker(TaskHandle_t worker, uint32_t phaseMs) {
  if (xSemaphoreTake(xRadioMutex, pdMS_TO_TICKS(phaseMs + 2000)) != pdTRUE) return false;
  ulTaskNotifyTake(pdTRUE, 0); // buang notifikasi sisa putaran lalu
  startScanTimeout(phaseMs);
  vTaskResume(worker);
  uint32_t got = ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(phaseMs + 3000));
  if (!got) {
    g_scanTimedOut = true; // minta pekerja berhenti di pemeriksaan berikutnya
    got = ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(20000));
  }
  stopScanTimeout();
  xSemaphoreGive(xRadioMutex);
  return got > 0 && !g_scanTimedOut;
}

// Kategori yang wajib terisi agar hasil boleh disebut lengkap
static bool reportComplete(AuditMode_t mode) {
  static const OwaspCode_t full[] = { OWASP_I1_WEAK_PASS, OWASP_I2_INSECURE_PORT, OWASP_I3_INSECURE_API,
                                      OWASP_I6_PRIVACY_ISSUE, OWASP_I7_INSECURE_XFER, OWASP_I9_INSECURE_DEF };
  static const OwaspCode_t ble[] = { OWASP_I6_PRIVACY_ISSUE, OWASP_I7_INSECURE_XFER };
  const OwaspCode_t* list = (mode == MODE_FULL) ? full : ble;
  size_t n = (mode == MODE_FULL) ? 6 : 2;
  AuditReport_t r; reportSnapshot(r);
  for (size_t i = 0; i < n; i++) {
    if (!r.cat[list[i]].tested) {
      Serial.printf("[COORD] Kategori %s belum sempat diuji\n", owaspName(list[i]));
      return false;
    }
  }
  return true;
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
    AuditMode_t mode = g_mode; // dikunci agar tombol MODE saat audit tidak mengubah penilaian
    g_phase = (mode == MODE_FULL) ? PH_WIFI : PH_BLE; // tombol START kini membatalkan

    if (mode == MODE_FULL) {
      if (!targetNetReachable()) {
        g_netUnreachable = true;
        Serial.println(F("[COORD] Target tak terjangkau di jaringan, fase WiFi/HTTP/MQTT dilewati"));
      } else if (!runWorker(hWiFiAudit, NET_PHASE_TIMEOUT_MS)) {
        Serial.println(F("[COORD] Fase jaringan timeout/terlewati"));
      }
    }
    // Fase BLE punya batas waktu sendiri, tetap jalan walau fase jaringan timeout
    if (!g_cancelRequested) {
      if (!runWorker(hBleAudit, BLE_PHASE_TIMEOUT_MS))
        Serial.println(F("[COORD] Fase BLE timeout/terlewati"));
    }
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
    } else if (!reportComplete(mode)) {
      // Ada kategori yang belum diuji, skor belum sah untuk disebut SECURE
      xSemaphoreTake(xReportMutex, portMAX_DELAY);
      g_report.risk = "TIDAK LENGKAP";
      xSemaphoreGive(xReportMutex);
      g_phase = PH_TIMEOUT;
      Serial.printf("===== AUDIT TIDAK LENGKAP: skor sementara %d/100 (%ums), ulangi audit =====\n",
                    score, (unsigned)(millis() - t0));
    } else {
      g_phase = PH_DONE;
      Serial.printf("===== AUDIT SELESAI: Skor %d/100 (%s) dalam %ums =====\n",
                    score, riskLabel(score), (unsigned)(millis() - t0));
      buzzerPattern(score); // pola bunyi sesuai risiko (LED diatur task UI)
    }
    // Laporan dikirim taskCloudPublisher saat fase DONE/TIMEOUT terdeteksi, supaya
    // client MQTT hanya dipakai dari satu task (PubSubClient tidak thread-safe).
    kickIdleTimer();
  }
}
