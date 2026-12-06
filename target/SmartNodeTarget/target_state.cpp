// target_state.cpp Mode keamanan, saklar fisik, LED, LDR, tamper (I10)
#include "target_state.h"
#include "target_config.h"
#include "esp_system.h"

// RTC_NOINIT_ATTR nilai tetap tersimpan saat software restart (bukan saat power off).
// Dipakai agar pengaturan parsial dari Serial tidak hilang setelah restart.
RTC_NOINIT_ATTR static uint32_t rtcMagic;
RTC_NOINIT_ATTR static uint32_t rtcFlags;
RTC_NOINIT_ATTR static uint32_t rtcSwitch;
#define RTC_MAGIC 0x16A0D170u

uint32_t g_flags = 0;
bool     g_switchHardened = false;
volatile uint32_t g_tamperLockUntil = 0;
volatile uint16_t g_ldrRaw = 0;
volatile bool     g_virtualLamp = false;
char g_apiToken[33] = {0};
SemaphoreHandle_t xStateMutex = nullptr;

extern volatile bool g_tamperEventPending; // diproses task MQTT (kirim alert)

struct FlagName { const char* name; uint32_t bit; };
static const FlagName FLAG_NAMES[] = {
  {"WIFI", HF_WIFI}, {"PORT", HF_PORT}, {"AUTH", HF_AUTH}, {"API", HF_API},
  {"PRIV", HF_PRIV}, {"BLE", HF_BLE},  {"MQTT", HF_MQTT}, {"TAMPER", HF_TAMPER},
};

const char* modeName() {
  if (g_flags == 0) return "VULNERABLE";
  if ((g_flags & HF_ALL) == HF_ALL) return "HARDENED";
  return "PARTIAL";
}

static void printStatus() {
  Serial.printf("\n[STATE] Mode: %s | flags=0x%02X | saklar=%s\n", modeName(),
                (unsigned)g_flags, g_switchHardened ? "AMAN" : "RENTAN");
  for (auto& f : FLAG_NAMES) {
    Serial.printf("   %-7s : %s\n", f.name, (g_flags & f.bit) ? "AMAN" : "RENTAN");
  }
}

void stateInit() {
  pinMode(PIN_SENSOR_PWR, OUTPUT); // nyalakan rail + sensor dulu
  digitalWrite(PIN_SENSOR_PWR, HIGH);
  delay(20); // tunggu tegangan sensor stabil
  pinMode(PIN_MODE_SWITCH, INPUT); // GPIO34 tidak punya pull-up internal -> pakai 10k eksternal
  pinMode(PIN_LED_RED, OUTPUT);
  pinMode(PIN_LED_GREEN, OUTPUT);
  pinMode(PIN_SW420, INPUT);
  analogReadResolution(12);

  g_switchHardened = digitalRead(PIN_MODE_SWITCH) == HIGH;
  uint32_t switchVal = g_switchHardened ? 1 : 0;

  // Pakai flag tersimpan hanya jika posisi saklar sama seperti sebelum restart
  if (rtcMagic == RTC_MAGIC && rtcSwitch == switchVal) {
    g_flags = rtcFlags & HF_ALL;
  } else {
    g_flags = g_switchHardened ? HF_ALL : 0;
    rtcMagic = RTC_MAGIC; rtcFlags = g_flags; rtcSwitch = switchVal;
  }

  // Token API acak per boot (hanya didapat lewat /login dengan kredensial benar)
  for (int i = 0; i < 16; i++) sprintf(&g_apiToken[i * 2], "%02x", (uint8_t)esp_random());

  xStateMutex = xSemaphoreCreateMutex();
  printStatus();
}

void stateRequestRestart(uint32_t newFlags) {
  rtcMagic = RTC_MAGIC;
  rtcFlags = newFlags & HF_ALL;
  rtcSwitch = g_switchHardened ? 1 : 0;
  Serial.printf("[STATE] Flag baru 0x%02X disimpan. Restart dalam 1 detik...\n", (unsigned)rtcFlags);
  delay(1000);
  ESP.restart();
}

void stateHandleSerial() {
  if (!Serial.available()) return;
  String line = Serial.readStringUntil('\n');
  line.trim();
  line.toUpperCase();
  if (line.length() == 0) return;

  if (line == "STATUS") { printStatus(); return; }
  if (line == "HELP") {
    Serial.println(F("Perintah: STATUS | HARDEN <NAMA|ALL> | VULN <NAMA|ALL> | TOKEN"));
    Serial.println(F("NAMA: WIFI PORT AUTH API PRIV BLE MQTT TAMPER"));
    return;
  }
  if (line == "TOKEN") { Serial.printf("[STATE] API token: %s\n", g_apiToken); return; }

  bool harden = line.startsWith("HARDEN ");
  bool vuln   = line.startsWith("VULN ");
  if (!harden && !vuln) { Serial.println(F("[STATE] Perintah tidak dikenal. Ketik HELP")); return; }

  String arg = line.substring(harden ? 7 : 5);
  arg.trim();
  uint32_t bits = 0;
  if (arg == "ALL") bits = HF_ALL;
  for (auto& f : FLAG_NAMES) if (arg == f.name) bits = f.bit;
  if (bits == 0) { Serial.println(F("[STATE] Nama proteksi tidak dikenal")); return; }

  uint32_t nf = harden ? (g_flags | bits) : (g_flags & ~bits);
  if (nf == g_flags) { Serial.println(F("[STATE] Tidak ada perubahan")); return; }
  stateRequestRestart(nf); // perubahan Wi-Fi AP/BLE butuh restart agar bersih
}

void stateUpdateLeds() {
  bool anyVuln   = (g_flags & HF_ALL) != HF_ALL;
  bool anySecure = g_flags != 0;
  if (isTamperLocked()) {
    bool on = (millis() / 150) % 2; // kedip cepat saat tamper
    digitalWrite(PIN_LED_RED, on);
    digitalWrite(PIN_LED_GREEN, !on);
    return;
  }
  digitalWrite(PIN_LED_RED, anyVuln); // Parsial merah + hijau menyala bersamaan
  digitalWrite(PIN_LED_GREEN, anySecure);
}

// Task pantau saklar mode
void taskModeMonitor(void* pv) {
  uint8_t stableCount = 0;
  for (;;) {
    stateHandleSerial();
    bool now = digitalRead(PIN_MODE_SWITCH) == HIGH;
    if (now != g_switchHardened) {
      if (++stableCount >= 5) { // debounce 5 x 60 ms
        Serial.printf("[STATE] Saklar dipindah ke Mode %s\n", now ? "AMAN" : "RENTAN");
        g_switchHardened = now;
        stateRequestRestart(now ? HF_ALL : 0);
      }
    } else {
      stableCount = 0;
    }
    vTaskDelay(pdMS_TO_TICKS(60));
  }
}

// ISR & Task sensor
// ISR hanya menghitung pulsa; keputusan tamper diambil task berdasar jumlah
// pulsa per jendela, jadi 1 sentuhan tunggal tidak langsung memicu lock.
static volatile uint16_t s_sw420Pulses = 0;
static void IRAM_ATTR sw420Isr() { s_sw420Pulses++; }

uint8_t lightPercent() { return (uint8_t)((uint32_t)g_ldrRaw * 100 / 4095); }

void taskSensor(void* pv) {
  if (isHardened(HF_TAMPER)) {
    attachInterrupt(digitalPinToInterrupt(PIN_SW420), sw420Isr, SW420_ACTIVE_HIGH ? RISING : FALLING);
    Serial.println(F("[I10] Deteksi tamper SW-420 AKTIF"));
  } else {
    Serial.println(F("[I10] Deteksi tamper NONAKTIF (Mode Rentan)"));
  }

  uint32_t lastTamper = 0;
  uint32_t winStart = millis();
  for (;;) {
    g_ldrRaw = analogRead(PIN_LDR);

    // evaluasi jumlah pulsa tiap TAMPER_WINDOW_MS, butuh getaran berkelanjutan
    if (millis() - winStart >= TAMPER_WINDOW_MS) {
      uint16_t pulses = s_sw420Pulses;
      s_sw420Pulses = 0;
      winStart = millis();
      if (pulses >= TAMPER_PULSE_MIN && millis() - lastTamper > TAMPER_REARM_MS) {
        lastTamper = millis();
        g_tamperLockUntil = millis() + TAMPER_LOCK_MS;
        g_tamperEventPending = true;
        Serial.printf("[I10] TAMPER TERDETEKSI (%u pulsa)! Layanan HTTP/BLE dikunci %u detik\n",
                      pulses, (unsigned)(TAMPER_LOCK_MS / 1000));
      }
    }
    stateUpdateLeds();
    vTaskDelay(pdMS_TO_TICKS(20));
  }
}
