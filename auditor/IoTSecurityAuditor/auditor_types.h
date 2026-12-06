// auditor_types.h Struktur data bersama (Queue, laporan, state)
#pragma once
#include <Arduino.h>
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"

// Kode OWASP IoT Top 10 yang dicakup (lihat SecAudit-ESP.md bagian 2)
typedef enum {
  OWASP_I1_WEAK_PASS      = 1,
  OWASP_I2_INSECURE_PORT  = 2,
  OWASP_I3_INSECURE_API   = 3,
  OWASP_I6_PRIVACY_ISSUE  = 6,
  OWASP_I7_INSECURE_XFER  = 7,
  OWASP_I9_INSECURE_DEF   = 9
} OwaspCode_t;
#define OWASP_SLOTS 6 // jumlah kategori yang dinilai

// Severity hasil tiap kategori
typedef enum { SEV_PASS = 0, SEV_MEDIUM = 1, SEV_HIGH = 2, SEV_CRITICAL = 3 } Severity_t;

// Satu temuan dikirim antar-task lewat Queue (Modul 3)
typedef struct {
  OwaspCode_t code; // kode OWASP
  uint8_t     severity; // Severity_t
  uint8_t     penalty; // bobot penalti (0..20)
  char        detail[64]; // ringkasan temuan singkat
} AuditFinding_t;

// Status per kategori dalam laporan akhir
typedef struct {
  bool    tested; // apakah kategori ini sempat diuji
  bool    pass; // true = aman (PASS), false = FAIL
  uint8_t penalty; // penalti yang diterapkan
  char    detail[64];
} CategoryResult_t;

// Laporan audit lengkap (dilindungi xReportMutex)
typedef struct {
  uint8_t          score; // 0..100
  const char*      risk; // "SECURE"/"WARNING"/"CRITICAL"/"IDLE"
  uint32_t         durationMs;
  char             targetIp[20];
  char             targetSsid[33];
  CategoryResult_t cat[10]; // diindeks langsung oleh kode OWASP (I1..I9)
  uint8_t          findingCount;
} AuditReport_t;

// Fase audit (untuk UI & koordinator)
typedef enum {
  PH_IDLE, PH_WIFI, PH_PORT, PH_HTTP, PH_MQTT, PH_BLE, PH_SCORING, PH_DONE, PH_TIMEOUT,
  PH_DISCOVER
} Phase_t;

// Mode audit (tombol Mode)
typedef enum { MODE_FULL = 0, MODE_BLE_ONLY = 1 } AuditMode_t;

// Objek global bersama (didefinisikan di IoTSecurityAuditor.ino)
extern QueueHandle_t      xFindingQueue; // AuditFinding_t dari task audit -> koordinator
extern SemaphoreHandle_t  xRadioMutex; // 1 pengguna radio 2.4GHz (Wi-Fi vs BLE)
extern SemaphoreHandle_t  xReportMutex; // lindungi g_report
extern SemaphoreHandle_t  xBtnStartSem; // ISR tombol Start -> koordinator
extern AuditReport_t      g_report;
extern volatile Phase_t   g_phase;
extern volatile AuditMode_t g_mode;
extern volatile bool      g_muted;
extern volatile bool      g_scanRequested;
extern volatile bool      g_scanTimedOut;
extern volatile bool      g_cancelRequested; // tombol START ditekan saat audit = batal
extern volatile bool      g_netUnreachable; // target offline saat audit, hasil jaringan tak valid
extern volatile bool      g_reportSent; // laporan audit terakhir sudah terkirim MQTT
extern volatile bool      g_discoverRequested; // minta pemindaian pasif (Discovery)
extern volatile bool      g_discoveryReady; // hasil Discovery siap dipublish ke Node-RED
extern char               g_targetIp[20]; // whitelist aktif (dari announce / fallback)

// Helper
const char* owaspName(OwaspCode_t c);
const char* phaseName(Phase_t p);
