// auditor_io.cpp Hardware Interrupt (Modul 5), Software Timer, Power (Modul 8)
// Tombol Start (GPIO4) ISR -> Binary Semaphore -> koordinator (mulai audit);
// ditekan saat audit berjalan = BATALKAN audit;
// sekaligus sumber wakeup dari light sleep.
// Tombol Mode (GPIO23) tekan singkat = aksi sesuai layar OLED (ganti Mode /
// detail temuan / mute saat scan), tekan lama = Mute.
// xScanTimeoutTimer one-shot 15s, cegah hang bila target tak merespons.
// xIdleSleepTimer one-shot 60s tanpa aktivitas -> light sleep.
#include <Arduino.h>
#include "esp_sleep.h"
#include "freertos/timers.h"
#include "auditor_io.h"
#include "auditor_config.h"
#include "auditor_ui.h"

static TimerHandle_t xScanTimeoutTimer = nullptr;
static TimerHandle_t xIdleSleepTimer   = nullptr;
static volatile bool g_sleepRequested  = false;

// ISR tombol Start
static volatile uint32_t lastStartIsr = 0;
static void IRAM_ATTR btnStartIsr() {
  uint32_t now = millis();
  if (now - lastStartIsr < 200) return; // debounce
  lastStartIsr = now;
  Phase_t p = g_phase;
  if (p != PH_IDLE && p != PH_DONE && p != PH_TIMEOUT) { // audit sedang jalan -> BATAL
    g_cancelRequested = true;
    g_scanTimedOut = true; // pekerja berhenti di pemeriksaan berikutnya
    return;
  }
  BaseType_t woken = pdFALSE;
  xSemaphoreGiveFromISR(xBtnStartSem, &woken);
  if (woken) portYIELD_FROM_ISR();
}

// Callback Software Timer
static void scanTimeoutCb(TimerHandle_t) {
  g_scanTimedOut = true; // dibaca koordinator
  Serial.println(F("[TIMER] Batas waktu fase habis — target lambat/tak merespons"));
}
static void idleSleepCb(TimerHandle_t) {
  g_sleepRequested = true; // diproses taskButtonHandler
}

void ioInit() {
  pinMode(PIN_BTN_START, INPUT_PULLUP);
  pinMode(PIN_BTN_MODE,  INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(PIN_BTN_START), btnStartIsr, FALLING);

  xScanTimeoutTimer = xTimerCreate("ScanTO", pdMS_TO_TICKS(SCAN_TIMEOUT_MS), pdFALSE, 0, scanTimeoutCb);
  xIdleSleepTimer   = xTimerCreate("IdleSlp", pdMS_TO_TICKS(IDLE_SLEEP_MS), pdFALSE, 0, idleSleepCb);
  if (!xScanTimeoutTimer || !xIdleSleepTimer) Serial.println(F("[TIMER] Gagal buat timer!"));
  kickIdleTimer();
}

void startScanTimeout(uint32_t ms) {
  g_scanTimedOut = g_cancelRequested; // pembatalan tombol tetap berlaku
  if (xScanTimeoutTimer) {
    xTimerChangePeriod(xScanTimeoutTimer, pdMS_TO_TICKS(ms), 0); // sekaligus start ulang
  }
}
void stopScanTimeout() {
  if (xScanTimeoutTimer) xTimerStop(xScanTimeoutTimer, 0);
}
void kickIdleTimer() {
  if (xIdleSleepTimer) xTimerReset(xIdleSleepTimer, 0);
}

// Power Management (Modul 8)
void enterLightSleep() {
  Serial.println(F("[PWR] Idle 60s -> LIGHT SLEEP. Tekan START utk bangun."));
  Serial.flush();
  uiShowSleepScreen(); // info 2 dtk, lalu panel OLED dimatikan
  // Matikan LED agar hemat; buzzer sudah LOW
  digitalWrite(PIN_LED_GREEN, LOW);
  digitalWrite(PIN_LED_YELLOW, LOW);
  digitalWrite(PIN_LED_RED, LOW);
  // Wakeup saat tombol Start (GPIO4) ditekan -> LOW (pakai ext0)
  esp_sleep_enable_ext0_wakeup((gpio_num_t)PIN_BTN_START, 0);
  esp_light_sleep_start(); // CPU & radio tidur, RAM terjaga
  Serial.println(F("[PWR] Bangun dari light sleep"));
  uiWake();
  kickIdleTimer();
  // Tekanan tombol yang membangunkan juga memicu audit
  xSemaphoreGive(xBtnStartSem);
}

// Task tombol Mode/Mute + idle sleep
void taskButtonHandler(void* pv) {
  for (;;) {
    // tombol Mode (polling + deteksi tekan lama)
    if (digitalRead(PIN_BTN_MODE) == LOW) {
      uint32_t t0 = millis();
      while (digitalRead(PIN_BTN_MODE) == LOW && millis() - t0 < 3000) vTaskDelay(pdMS_TO_TICKS(20));
      uint32_t held = millis() - t0;
      kickIdleTimer();
      if (held >= LONGPRESS_MS) {
        g_muted = !g_muted;
        Serial.printf("[BTN] Mute buzzer %s\n", g_muted ? "ON" : "OFF");
      } else if (held > 30) {
        uiModeButton(); // aksi tergantung layar OLED
      }
    }
    // idle -> light sleep (hanya saat idle, bukan saat audit)
    if (g_sleepRequested) {
      g_sleepRequested = false;
      if (g_phase == PH_IDLE || g_phase == PH_DONE || g_phase == PH_TIMEOUT)
        enterLightSleep();
    }
    vTaskDelay(pdMS_TO_TICKS(30));
  }
}
