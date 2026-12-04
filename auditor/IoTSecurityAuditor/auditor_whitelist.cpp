// auditor_whitelist.cpp Implementasi daftar izin audit (NVS)
// Disimpan di namespace "auditwl" kunci "n" (jumlah) + "ip0".."ip7".
// Diakses dari beberapa task (koordinator, cloud), jadi dilindungi mutex
// internal agar aman dipakai FreeRTOS.
#include <Preferences.h>
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "auditor_whitelist.h"

static char              s_ip[WL_MAX][WL_IP_LEN];
static uint8_t           s_count = 0;
static Preferences       s_prefs;
static SemaphoreHandle_t s_mx = nullptr;

static void lock()   { if (s_mx) xSemaphoreTake(s_mx, portMAX_DELAY); }
static void unlock() { if (s_mx) xSemaphoreGive(s_mx); }

static void saveToNvs() {
  s_prefs.begin("auditwl", false);
  s_prefs.putUChar("n", s_count);
  char key[6];
  for (uint8_t i = 0; i < WL_MAX; i++) {
    snprintf(key, sizeof(key), "ip%u", i);
    if (i < s_count) s_prefs.putString(key, s_ip[i]);
    else             s_prefs.remove(key);
  }
  s_prefs.end();
}

void wlInit() {
  if (!s_mx) s_mx = xSemaphoreCreateMutex();
  lock();
  s_prefs.begin("auditwl", true); // read-only
  s_count = s_prefs.getUChar("n", 0);
  if (s_count > WL_MAX) s_count = WL_MAX;
  char key[6];
  for (uint8_t i = 0; i < s_count; i++) {
    snprintf(key, sizeof(key), "ip%u", i);
    String v = s_prefs.getString(key, "");
    strncpy(s_ip[i], v.c_str(), WL_IP_LEN - 1);
    s_ip[i][WL_IP_LEN - 1] = '\0';
  }
  s_prefs.end();
  unlock();
  Serial.printf("[WL] Dimuat dari NVS: %u perangkat diizinkan\n", s_count);
}

static bool validIp(const char* ip) {
  if (!ip || ip[0] == '\0') return false;
  if (strcmp(ip, "0.0.0.0") == 0) return false;
  if (strlen(ip) >= WL_IP_LEN) return false;
  int dots = 0;
  for (const char* p = ip; *p; p++) {
    if (*p == '.') dots++;
    else if (*p < '0' || *p > '9') return false;
  }
  return dots == 3;
}

bool wlAdd(const char* ip) {
  if (!validIp(ip)) { Serial.printf("[WL] IP tidak valid: %s\n", ip ? ip : "(null)"); return false; }
  lock();
  for (uint8_t i = 0; i < s_count; i++)
    if (strcmp(s_ip[i], ip) == 0) { unlock(); return true; } // sudah ada
  if (s_count >= WL_MAX) { unlock(); Serial.println(F("[WL] Daftar penuh")); return false; }
  strncpy(s_ip[s_count], ip, WL_IP_LEN - 1);
  s_ip[s_count][WL_IP_LEN - 1] = '\0';
  s_count++;
  saveToNvs();
  unlock();
  Serial.printf("[WL] + %s diizinkan diaudit (total %u)\n", ip, s_count);
  return true;
}

bool wlRemove(const char* ip) {
  if (!ip) return false;
  lock();
  for (uint8_t i = 0; i < s_count; i++) {
    if (strcmp(s_ip[i], ip) == 0) {
      for (uint8_t j = i; j + 1 < s_count; j++) strcpy(s_ip[j], s_ip[j + 1]);
      s_count--;
      saveToNvs();
      unlock();
      Serial.printf("[WL] - %s dicabut (total %u)\n", ip, s_count);
      return true;
    }
  }
  unlock();
  return false;
}

void wlClear() {
  lock();
  s_count = 0;
  saveToNvs();
  unlock();
  Serial.println(F("[WL] Daftar dikosongkan"));
}

bool wlAllows(const char* ip) {
  if (!ip || ip[0] == '\0') return false;
  lock();
  bool ok = false;
  for (uint8_t i = 0; i < s_count; i++)
    if (strcmp(s_ip[i], ip) == 0) { ok = true; break; }
  unlock();
  return ok;
}

uint8_t wlCount() { return s_count; }

const char* wlGet(uint8_t idx) {
  return (idx < s_count) ? s_ip[idx] : "";
}

void wlToJsonArray(String& out) {
  lock();
  out = "[";
  for (uint8_t i = 0; i < s_count; i++) {
    if (i) out += ",";
    out += "\""; out += s_ip[i]; out += "\"";
  }
  out += "]";
  unlock();
}
