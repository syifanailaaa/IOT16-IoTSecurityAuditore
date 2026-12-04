// auditor_score.cpp Mesin skor keamanan (Modul 4 akses g_report via Mutex)
// Rumus Score = max(0, 100 - sum(penalti temuan))
#include "auditor_score.h"
#include "auditor_config.h"

void reportReset() {
  xSemaphoreTake(xReportMutex, portMAX_DELAY);
  g_report.score = 100;
  g_report.risk = "IDLE";
  g_report.durationMs = 0;
  g_report.findingCount = 0;
  strncpy(g_report.targetIp, g_targetIp, sizeof(g_report.targetIp) - 1);
  g_report.targetSsid[0] = '\0';
  for (int i = 0; i < 10; i++) {
    g_report.cat[i].tested = false;
    g_report.cat[i].pass = true;
    g_report.cat[i].penalty = 0;
    g_report.cat[i].detail[0] = '\0';
  }
  xSemaphoreGive(xReportMutex);
}

void reportApplyFinding(const AuditFinding_t& f) {
  xSemaphoreTake(xReportMutex, portMAX_DELAY);
  CategoryResult_t& c = g_report.cat[f.code];
  bool alreadyFailed = c.tested && !c.pass; // I7 dinilai 2x (MQTT & BLE) FAIL bersifat lengket
  c.tested = true;
  if (f.severity != SEV_PASS) {
    c.pass = false;
    c.penalty = f.penalty; // penalti kategori tetap, tidak ditambah 2x
    strncpy(c.detail, f.detail, sizeof(c.detail) - 1);
    c.detail[sizeof(c.detail) - 1] = '\0';
  } else if (!alreadyFailed) {
    c.pass = true;
    c.penalty = 0;
    strncpy(c.detail, f.detail, sizeof(c.detail) - 1);
    c.detail[sizeof(c.detail) - 1] = '\0';
  }
  g_report.findingCount++;
  xSemaphoreGive(xReportMutex);
}

uint8_t reportComputeScore() {
  xSemaphoreTake(xReportMutex, portMAX_DELAY);
  int total = 0;
  for (int i = 0; i < 10; i++)
    if (g_report.cat[i].tested && !g_report.cat[i].pass) total += g_report.cat[i].penalty;
  int score = 100 - total;
  if (score < 0) score = 0;
  g_report.score = (uint8_t)score;
  g_report.risk = riskLabel(g_report.score);
  xSemaphoreGive(xReportMutex);
  return (uint8_t)score;
}

const char* riskLabel(uint8_t score) {
  if (score >= 80) return "SECURE";
  if (score >= 50) return "WARNING";
  return "CRITICAL";
}

void reportSnapshot(AuditReport_t& out) {
  xSemaphoreTake(xReportMutex, portMAX_DELAY);
  out = g_report;
  xSemaphoreGive(xReportMutex);
}
