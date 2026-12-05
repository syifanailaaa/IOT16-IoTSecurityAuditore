// target_ble.cpp BLE GATT Server SmartNode
// Mode Rentan nama BLE + manufacturer data membocorkan identitas (I6),
// alamat Public MAC tetap, characteristic bisa READ/WRITE
// tanpa pairing (I7).
// Mode Aman alamat Random (berganti tiap boot), nama generik (I6),
// characteristic wajib pairing terenkripsi + MITM (I7)
// sesuai konsep Modul 6.7 (LE Secure Connections + Passkey).
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>
#include <BLE2902.h>
#include <BLESecurity.h>
#include "esp_system.h"
#include "target_ble.h"
#include "target_state.h"
#include "target_config.h"

static BLECharacteristic* chSensor = nullptr;
static BLECharacteristic* chControl = nullptr;

class ServerCb : public BLEServerCallbacks {
  void onConnect(BLEServer* s) override {
    Serial.println(F("[BLE] Client terhubung"));
  }
  void onDisconnect(BLEServer* s) override {
    Serial.println(F("[BLE] Client terputus, advertising ulang"));
    BLEDevice::startAdvertising();
  }
};

class ControlCb : public BLECharacteristicCallbacks {
  void onWrite(BLECharacteristic* c) override {
    if (isTamperLocked()) { Serial.println(F("[BLE] Write ditolak (tamper lock)")); return; }
    auto v = c->getValue();
    Serial.printf("[BLE] Control ditulis: '%s'\n", v.c_str());
    if (v.length() > 0) g_virtualLamp = (v[0] == '1' || v[0] == 'o' || v[0] == 'O');
  }
};

void bleServerInit() {
  bool priv = isHardened(HF_PRIV);
  bool sec  = isHardened(HF_BLE);

  BLEDevice::init(priv ? BLE_NAME_SECURE : BLE_NAME_VULN);

  if (sec) {
    // Keamanan GATT (Modul 6.7) LE Secure Connections + MITM + bonding, passkey statis
    BLEDevice::setEncryptionLevel(ESP_BLE_SEC_ENCRYPT_MITM);
    BLESecurity* security = new BLESecurity();
    security->setStaticPIN(BLE_PASSKEY);
    security->setAuthenticationMode(ESP_LE_AUTH_REQ_SC_MITM_BOND);
    security->setCapability(ESP_IO_CAP_OUT);
    security->setInitEncryptionKey(ESP_BLE_ENC_KEY_MASK | ESP_BLE_ID_KEY_MASK);
    security->setRespEncryptionKey(ESP_BLE_ENC_KEY_MASK | ESP_BLE_ID_KEY_MASK);
  }

  BLEServer* server = BLEDevice::createServer();
  server->setCallbacks(new ServerCb());
  BLEService* svc = server->createService(BLE_SERVICE_UUID);

  chSensor = svc->createCharacteristic(BLE_CHAR_SENSOR,
               BLECharacteristic::PROPERTY_READ | BLECharacteristic::PROPERTY_NOTIFY);
  chSensor->addDescriptor(new BLE2902());
  chControl = svc->createCharacteristic(BLE_CHAR_CONTROL,
               BLECharacteristic::PROPERTY_READ | BLECharacteristic::PROPERTY_WRITE);
  chControl->setCallbacks(new ControlCb());
  chControl->setValue("0");

  if (sec) {
    chSensor->setAccessPermissions(ESP_GATT_PERM_READ_ENC_MITM);
    chControl->setAccessPermissions(ESP_GATT_PERM_READ_ENC_MITM | ESP_GATT_PERM_WRITE_ENC_MITM);
  }
  svc->start();

  // Advertising
  BLEAdvertising* adv = BLEDevice::getAdvertising();
  BLEAdvertisementData advData, scanResp;
  advData.setFlags(ESP_BLE_ADV_FLAG_GEN_DISC | ESP_BLE_ADV_FLAG_BREDR_NOT_SPT);
  advData.setCompleteServices(BLEUUID(BLE_SERVICE_UUID));
  if (priv) {
    scanResp.setName(BLE_NAME_SECURE);
  } else {
    scanResp.setName(BLE_NAME_VULN);
    // Manufacturer data (2 byte company ID uji 0xFFFF + teks) berisi identitas pemilik
    scanResp.setManufacturerData("\xFF\xFF" "OWNER:Budi");
  }
  adv->setAdvertisementData(advData);
  adv->setScanResponseData(scanResp);

  if (priv) {
    // Random static address 2 bit teratas = 11. Berganti setiap boot (anti-tracking).
    esp_bd_addr_t rnd;
    for (int i = 0; i < 6; i++) rnd[i] = (uint8_t)esp_random();
    rnd[0] |= 0xC0;
    adv->setDeviceAddress(rnd, BLE_ADDR_TYPE_RANDOM);
    Serial.printf("[I6] BLE memakai Random Address %02X:%02X:%02X:%02X:%02X:%02X\n",
                  rnd[0], rnd[1], rnd[2], rnd[3], rnd[4], rnd[5]);
  } else {
    Serial.printf("[I6] BLE memakai Public MAC %s (mudah dilacak)\n",
                  BLEDevice::getAddress().toString().c_str());
  }
  BLEDevice::startAdvertising();
  Serial.printf("[I7] GATT %s\n", sec ? "terlindungi (pairing + MITM, passkey)" : "TERBUKA tanpa pairing");
}

void bleServerUpdate() {
  if (!chSensor) return;
  char buf[48];
  if (isHardened(HF_PRIV))
    snprintf(buf, sizeof(buf), "ldr=%u;lamp=%d", g_ldrRaw, g_virtualLamp);
  else
    snprintf(buf, sizeof(buf), "ldr=%u;lamp=%d;owner=Budi", g_ldrRaw, g_virtualLamp);
  chSensor->setValue((uint8_t*)buf, strlen(buf));
}
