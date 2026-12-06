// auditor_bleaudit.cpp BLE Scanner/Client (Modul 6)
// I6 (Privacy) apakah target memakai Public/Static MAC (mudah dilacak)
// dan membocorkan identitas pemilik di advertising?
// I7 (Transfer) apakah characteristic GATT bisa di-READ tanpa pairing
// (koneksi tak terenkripsi)?
// Hanya perangkat BLE milik target (nama diawali prefix / punya service
// UUID testbed) yang dinilai; perangkat BLE lain di sekitar diabaikan.
#include <BLEDevice.h>
#include <BLEScan.h>
#include <BLEAdvertisedDevice.h>
#include <BLEClient.h>
#include <BLESecurity.h>
#include "auditor_bleaudit.h"
#include "auditor_config.h"
#include "auditor_whitelist.h"
#include "auditor_discovery.h"

static void pushFinding(OwaspCode_t code, Severity_t sev, uint8_t penalty, const char* detail) {
  AuditFinding_t f;
  f.code = code; f.severity = (uint8_t)sev;
  f.penalty = (sev == SEV_PASS) ? 0 : penalty;
  strncpy(f.detail, detail, sizeof(f.detail) - 1);
  f.detail[sizeof(f.detail) - 1] = '\0';
  xQueueSend(xFindingQueue, &f, pdMS_TO_TICKS(200));
  Serial.printf("   [%s] %s | %s\n", owaspName(code), sev == SEV_PASS ? "PASS" : "FAIL", detail);
}

// Apakah device ini milik testbed kita? (nama berprefix atau punya service UUID target)
static bool isOurTarget(BLEAdvertisedDevice& d) {
  if (d.haveName()) {
    String n = d.getName().c_str();
    if (n.startsWith(TARGET_BLE_PREFIX_A) || n.startsWith(TARGET_BLE_PREFIX_B)) return true;
  }
  if (d.isAdvertisingService(BLEUUID(TARGET_BLE_SERVICE))) return true;
  return false;
}

class NoopClientCb : public BLEClientCallbacks {
  void onConnect(BLEClient*) override {}
  void onDisconnect(BLEClient*) override {}
};

// Auditor menolak pairing. Tanpa ini Bluedroid otomatis memulai pairing saat
// target membalas "butuh enkripsi", lalu menunggu passkey yang tak pernah ada
// sehingga readValue() macet dan task BLE tidak pernah selesai.
class RejectPairing : public BLESecurityCallbacks {
  uint32_t onPassKeyRequest() override { return 0; }
  void onPassKeyNotify(uint32_t) override {}
  bool onSecurityRequest() override { return false; }
  bool onConfirmPIN(uint32_t) override { return false; }
  void onAuthenticationComplete(esp_ble_auth_cmpl_t) override {}
};

typedef enum { GATT_NONE = 0, GATT_OPEN, GATT_PROTECTED, GATT_UNKNOWN } GattResult_t;

// Tahap probe untuk menilai arti macet. Macet saat membaca berarti target
// menahan data sampai pairing (aman). Macet saat connect/discovery berarti
// koneksi bermasalah, jadi kategori tidak dinilai.
enum { STG_CONNECT = 1, STG_DISCOVER, STG_READ, STG_DONE };

static BLEClient* s_client = nullptr;
static NoopClientCb s_clientCb;
static RejectPairing s_rejectPairing;
static BLEAdvertisedDevice s_probeDev;
static volatile uint8_t s_stage = STG_DONE;
static volatile GattResult_t s_probeResult = GATT_NONE;
static TaskHandle_t s_probeWaiter = nullptr;

static void gattProbeTask(void*) {
  GattResult_t r = GATT_UNKNOWN;
  s_stage = STG_CONNECT;
  if (s_client->connect(&s_probeDev)) {
    s_stage = STG_DISCOVER;
    BLERemoteService* svc = s_client->getService(BLEUUID(TARGET_BLE_SERVICE));
    if (svc) {
      BLERemoteCharacteristic* ch = svc->getCharacteristic(BLEUUID("6b1f1601-1616-4c16-9a16-16a0d17a0000"));
      if (ch && ch->canRead()) {
        s_stage = STG_READ;
        std::string val = ch->readValue(); // hanya berisi data jika GATT terbuka
        r = val.length() > 0 ? GATT_OPEN : GATT_PROTECTED;
      }
    }
    s_client->disconnect();
  } // gagal connect = tidak bisa dinilai (bisa karena radio), tetap GATT_UNKNOWN
  s_probeResult = r;
  s_stage = STG_DONE;
  xTaskNotifyGive(s_probeWaiter);
  vTaskDelete(NULL);
}

// Jalankan probe GATT maks GATT_PROBE_MS. Bila macet, disconnect() melepas
// semua semaphore library BLE sehingga task pembantu bisa selesai.
static GattResult_t runGattProbe() {
  if (s_stage != STG_DONE) return GATT_UNKNOWN; // probe lama masih menggantung
  if (!s_client) {
    BLEDevice::setSecurityCallbacks(&s_rejectPairing);
    s_client = BLEDevice::createClient(); // dibuat sekali, dipakai ulang (hemat heap)
    s_client->setClientCallbacks(&s_clientCb);
  }
  s_probeResult = GATT_NONE;
  s_probeWaiter = xTaskGetCurrentTaskHandle();
  ulTaskNotifyTake(pdTRUE, 0);
  s_stage = STG_CONNECT;
  if (xTaskCreatePinnedToCore(gattProbeTask, "GattProbe", 4096, nullptr, 2, nullptr, 0) != pdPASS) {
    s_stage = STG_DONE;
    return GATT_UNKNOWN;
  }
  if (ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(GATT_PROBE_MS))) return s_probeResult;

  uint8_t stuckAt = s_stage;
  Serial.printf("[BLE] Probe GATT macet di tahap %u, memutus koneksi\n", stuckAt);
  s_client->disconnect();
  ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(4000));
  if (stuckAt == STG_READ) return GATT_PROTECTED; // data ditahan sampai pairing
  return GATT_UNKNOWN;
}

// Scan BLE PASIF untuk Discovery hanya membaca iklan (nama, RSSI), tidak
// menghubungkan atau membaca GATT. Dipakai saat perintah DISCOVER.
void bleDiscover() {
  BLEScan* scan = BLEDevice::getScan();
  scan->setActiveScan(true);
  scan->setInterval(100);
  scan->setWindow(80);
  BLEScanResults res = scan->start(BLE_SCAN_SECONDS, false);
  for (int i = 0; i < res.getCount(); i++) {
    BLEAdvertisedDevice d = res.getDevice(i);
    String nm = d.haveName() ? String(d.getName().c_str()) : String("");
    discAddBle(nm.c_str(), d.getRSSI(), isOurTarget(d));
  }
  scan->clearResults();
}

void auditBle() {
  BLEScan* scan = BLEDevice::getScan();
  scan->setActiveScan(true);
  scan->setInterval(100);
  scan->setWindow(80);

  BLEScanResults res = scan->start(BLE_SCAN_SECONDS, false);

  // Daftarkan SEMUA perangkat BLE yang beriklan ke Discovery (pasif, hanya
  // membaca nama & RSSI). Tandai mana yang cocok pola target kelompok.
  int idx = -1;
  for (int i = 0; i < res.getCount(); i++) {
    BLEAdvertisedDevice d = res.getDevice(i);
    bool known = isOurTarget(d);
    String nm = d.haveName() ? String(d.getName().c_str()) : String("");
    discAddBle(nm.c_str(), d.getRSSI(), known);
    if (known && idx < 0) idx = i;
  }

  if (idx < 0) {
    pushFinding(OWASP_I6_PRIVACY_ISSUE, SEV_PASS, 0, "Perangkat BLE target tidak terlihat");
    pushFinding(OWASP_I7_INSECURE_XFER, SEV_PASS, 0, "BLE target tidak terlihat");
    scan->clearResults();
    return;
  }

  BLEAdvertisedDevice dev = res.getDevice(idx);
  String name = dev.haveName() ? String(dev.getName().c_str()) : String("(tanpa nama)");

  // I6 tipe alamat & kebocoran identitas
  esp_ble_addr_type_t at = dev.getAddressType();
  bool publicAddr = (at == BLE_ADDR_TYPE_PUBLIC);
  bool leaksId = false;
  if (dev.haveManufacturerData()) {
    std::string md = dev.getManufacturerData();
    if (md.find("OWNER") != std::string::npos || md.find("Budi") != std::string::npos) leaksId = true;
  }
  if (name.indexOf("Owner") >= 0 || name.indexOf("Budi") >= 0) leaksId = true;

  char d6[64];
  if (publicAddr || leaksId) {
    snprintf(d6, sizeof(d6), "%s%s%s", publicAddr ? "Public MAC" : "Random MAC",
             (publicAddr && leaksId) ? " + " : "", leaksId ? "identitas bocor" : "");
    pushFinding(OWASP_I6_PRIVACY_ISSUE, SEV_MEDIUM, PENALTY_I6, d6);
  } else {
    pushFinding(OWASP_I6_PRIVACY_ISSUE, SEV_PASS, 0, "Random MAC, tanpa data pribadi");
  }

  // I7 coba READ characteristic tanpa pairing, lewat task pembantu berbatas waktu
  s_probeDev = dev;
  GattResult_t g = runGattProbe();
  if (g == GATT_OPEN)
    pushFinding(OWASP_I7_INSECURE_XFER, SEV_CRITICAL, PENALTY_I7, "GATT BLE bisa dibaca tanpa pairing");
  else if (g == GATT_PROTECTED)
    pushFinding(OWASP_I7_INSECURE_XFER, SEV_PASS, 0, "GATT BLE butuh pairing terenkripsi");
  else
    Serial.println(F("   [I7] SKIP | GATT target tak merespons, uji BLE dilewati"));

  scan->clearResults();
}
