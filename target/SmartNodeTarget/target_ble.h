// target_ble.h BLE GATT Server SmartNode (Modul 6)
#pragma once
#include <Arduino.h>

void bleServerInit(); // inisialisasi BLE sesuai flag HF_PRIV & HF_BLE
void bleServerUpdate(); // perbarui nilai characteristic sensor (dipanggil periodik)
