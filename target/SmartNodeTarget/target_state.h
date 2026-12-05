// target_state.h Status keamanan SmartNode (Mode Rentan / Aman / Parsial)
#pragma once
#include <Arduino.h>
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

// Setiap bit = 1 proteksi aktif (hardened). 0 = masih rentan.
enum HardenFlag : uint32_t {
  HF_WIFI   = 1u << 0, // I9 SoftAP WPA2 + SSID non-default
  HF_PORT   = 1u << 1, // I2 Telnet (23) & debug port (8080) ditutup
  HF_AUTH   = 1u << 2, // I1 kredensial kuat + lockout
  HF_API    = 1u << 3, // I3 token wajib + rate limit
  HF_PRIV   = 1u << 4, // I6 BLE random address, tanpa data pribadi
  HF_BLE    = 1u << 5, // I7 GATT wajib pairing terenkripsi (MITM)
  HF_MQTT   = 1u << 6, // I7 payload MQTT terenkripsi AES
  HF_TAMPER = 1u << 7, // I10 sensor getar SW-420 aktif
};
#define HF_ALL 0xFFu

extern uint32_t g_flags; // proteksi yang aktif (dibaca semua task)
extern bool     g_switchHardened; // posisi saklar fisik saat boot
extern volatile uint32_t g_tamperLockUntil; // millis() sampai layanan terkunci (I10)
extern volatile uint16_t g_ldrRaw; // nilai ADC LDR terakhir
extern volatile bool     g_virtualLamp; // "aktuator virtual" yang bisa diubah via /control & BLE
extern char g_apiToken[33]; // token API (dibuat acak tiap boot)
extern SemaphoreHandle_t xStateMutex;

inline bool isHardened(uint32_t f) { return (g_flags & f) != 0; }
inline bool isTamperLocked() { return (int32_t)(g_tamperLockUntil - millis()) > 0; }

const char* modeName(); // "VULNERABLE" / "HARDENED" / "PARTIAL"
void stateInit(); // baca saklar + flag tersimpan
void stateRequestRestart(uint32_t newFlags); // simpan flag lalu restart
void stateHandleSerial(); // perintah Serial HARDEN/VULN/STATUS/HELP
void stateUpdateLeds(); // LED merah/hijau sesuai mode
void taskModeMonitor(void* pv); // pantau saklar mode (restart jika berubah)
void taskSensor(void* pv); // baca LDR + tangani tamper SW-420
uint8_t lightPercent();
