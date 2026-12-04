// auditor_whitelist.h Daftar izin audit (consent) multi-perangkat
// Auditor hanya melakukan audit AKTIF (port/HTTP/MQTT/BLE) ke perangkat
// yang ada di daftar ini. Daftar diisi oleh operator lewat Node-RED
// setelah melihat hasil Discovery -> ini bukti PERSETUJUAN pemilik.
// Disimpan di NVS (flash) agar tidak hilang saat restart.
#pragma once
#include <Arduino.h>

#define WL_MAX      8 // maksimum perangkat yang diizinkan sekaligus
#define WL_IP_LEN   20

void wlInit(); // muat daftar dari NVS
bool wlAdd(const char* ip); // tambah IP (true bila berhasil / sudah ada)
bool wlRemove(const char* ip); // hapus IP
void wlClear(); // kosongkan seluruh daftar
bool wlAllows(const char* ip); // true jika ip diizinkan diaudit
uint8_t wlCount(); // jumlah IP dalam daftar
const char* wlGet(uint8_t idx); // IP ke-idx (atau "" bila di luar rentang)
void wlToJsonArray(String& out); // "[\"ip1\",\"ip2\"]" untuk status MQTT
