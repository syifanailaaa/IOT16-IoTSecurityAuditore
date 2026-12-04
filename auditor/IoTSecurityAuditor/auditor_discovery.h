// auditor_discovery.h Pemindaian PASIF perangkat di sekitar
// Discovery hanya MEMBACA sinyal yang memang dipancarkan perangkat
// (beacon Wi-Fi, iklan BLE, record mDNS). TIDAK ada koneksi, login,
// atau probe aktif di sini. Hasilnya ditampilkan agar operator memilih
// mana yang boleh diaudit (lihat auditor_whitelist).
#pragma once
#include <Arduino.h>
#include "auditor_whitelist.h" // untuk WL_IP_LEN

#define DISC_MAX   16 // maksimum perangkat yang dicatat per pemindaian

typedef enum { SRC_WIFI = 0, SRC_BLE = 1, SRC_MDNS = 2 } DiscSource_t;

typedef struct {
  uint8_t  source; // DiscSource_t
  char     name[33]; // SSID / nama BLE / hostname mDNS
  char     ip[WL_IP_LEN]; // IP bila diketahui (mDNS), selain itu ""
  int16_t  rssi; // kekuatan sinyal (WiFi/BLE), 0 bila tak relevan
  bool     openOrDefault; // WiFi OPEN / nama berpola bawaan pabrik -> perlu perhatian
  bool     isKnownTarget; // cocok pola SmartNode kelompok sendiri
} DiscDevice_t;

void discReset(); // kosongkan hasil sebelum pemindaian baru
uint8_t discRun(); // jalankan WiFi+mDNS scan pasif, kembalikan jumlah
uint8_t discAddBle(const char* name, int rssi, bool known); // dipanggil dari fase BLE
uint8_t discCount();
const DiscDevice_t* discGet(uint8_t idx);
