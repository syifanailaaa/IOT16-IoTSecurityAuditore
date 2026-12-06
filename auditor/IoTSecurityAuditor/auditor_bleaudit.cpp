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

  // I7 coba READ characteristic tanpa pairing.
  // Client dibuat sekali lalu dipakai ulang, sebelumnya tiap audit membuat
  // client baru tanpa dihapus sehingga heap terus turun hingga crash.
  static BLEClient* client = nullptr;
  static NoopClientCb clientCb;
  if (!client) {
    client = BLEDevice::createClient();
    client->setClientCallbacks(&clientCb);
  }
  bool openRead = false, protectedOk = false;

  if (client->connect(&dev)) {
    BLERemoteService* svc = client->getService(BLEUUID(TARGET_BLE_SERVICE));
    if (svc) {
      BLERemoteCharacteristic* ch = svc->getCharacteristic(BLEUUID("6b1f1601-1616-4c16-9a16-16a0d17a0000"));
      if (ch && ch->canRead()) {
        std::string val = ch->readValue(); // tanpa pairing sukses hanya jika GATT terbuka
        if (val.length() > 0) openRead = true;
        else protectedOk = true; // kosong = ditolak krn butuh enkripsi
      }
    }
    client->disconnect();
    for (int i = 0; i < 20 && client->isConnected(); i++) vTaskDelay(pdMS_TO_TICKS(50));
  } else {
    protectedOk = true; // koneksi butuh pairing/aman
  }

  if (openRead)
    pushFinding(OWASP_I7_INSECURE_XFER, SEV_CRITICAL, PENALTY_I7, "GATT BLE bisa dibaca tanpa pairing");
  else
    pushFinding(OWASP_I7_INSECURE_XFER, SEV_PASS, 0, "GATT BLE butuh pairing terenkripsi");

  scan->clearResults();
}
