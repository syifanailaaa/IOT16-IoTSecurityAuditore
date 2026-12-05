// auditor_ui.cpp Antarmuka lokal ESP32 #1 (Modul output)
// OLED SSD1306 128x64 (I2C), LED Hijau/Kuning/Merah, Active Buzzer.
// Layar dibagi 3 zona (cocok untuk OLED dua warna kuning-biru)
// Header y=0..15 (judul/skor) | Body y=18..53 | Footer y=56..63 (petunjuk tombol)
// State layar STANDBY, SCANNING, SUMMARY, DETAIL, TIMEOUT, CANCELLED.
// Layar hanya digambar ulang bila isinya berubah (dirty flag) agar tidak berkedip.
// Jika USE_OLED = 0 / OLED tidak terdeteksi, perubahan layar dicetak ke Serial.
#include <WiFi.h>
#include "auditor_ui.h"
#include "auditor_config.h"
#include "auditor_score.h"
#include "auditor_cloud.h"
#include "auditor_whitelist.h"
#include "auditor_discovery.h"

#if USE_OLED
  #include <Wire.h>
  #include <Adafruit_GFX.h>
  #include <Adafruit_SSD1306.h>
  static Adafruit_SSD1306 oled(OLED_W, OLED_H, &Wire, -1);
#endif
static bool oledOk = false;
static SemaphoreHandle_t xOledMutex = nullptr; // OLED dipakai task UI & task tombol (sleep)

typedef enum { UI_STANDBY, UI_SCANNING, UI_SUMMARY, UI_DETAIL, UI_TIMEOUT, UI_CANCELLED,
               UI_DISCOVER, UI_DEVLIST } UiState_t;
static const char* UI_NAMES[] = { "STANDBY", "SCANNING", "SUMMARY", "DETAIL", "TIMEOUT",
                                  "CANCELLED", "DISCOVER", "DEVLIST" };

static volatile bool s_btnMode = false; // tekan singkat MODE (diproses task UI)
static volatile bool s_sleeping = false; // jangan gambar saat layar sleep
static volatile bool s_wakeReset = false; // setelah bangun kembali ke STANDBY

// Urutan kategori di layar (2 kolom I1 I2 I3 | I6 I7 I9)
static const OwaspCode_t CODES[OWASP_SLOTS] = {
  OWASP_I1_WEAK_PASS, OWASP_I2_INSECURE_PORT, OWASP_I3_INSECURE_API,
  OWASP_I6_PRIVACY_ISSUE, OWASP_I7_INSECURE_XFER, OWASP_I9_INSECURE_DEF };
static const char* LBL[OWASP_SLOTS]  = { "I1", "I2", "I3", "I6", "I7", "I9" };
static const char* NAMA[OWASP_SLOTS] = { "Weak Password", "Insecure Services", "Insecure API",
                                         "Privacy Issue", "Insecure Transfer", "Insecure Default" };

// LED & Buzzer
void ledShowScore(uint8_t score) {
  const char* r = riskLabel(score);
  digitalWrite(PIN_LED_GREEN,  strcmp(r, "SECURE") == 0);
  digitalWrite(PIN_LED_YELLOW, strcmp(r, "WARNING") == 0);
  digitalWrite(PIN_LED_RED,    strcmp(r, "CRITICAL") == 0 ? (millis() / 300) % 2 : LOW); // merah berkedip
}

static void ledAll(bool g, bool y, bool r) {
  digitalWrite(PIN_LED_GREEN, g); digitalWrite(PIN_LED_YELLOW, y); digitalWrite(PIN_LED_RED, r);
}

void buzzerPattern(uint8_t score) {
  if (g_muted) return;
  const char* r = riskLabel(score);
  int beeps = (strcmp(r, "SECURE") == 0) ? 1 : (strcmp(r, "WARNING") == 0) ? 2 : 3;
  int onMs  = (beeps == 1) ? 150 : (beeps == 2) ? 200 : 120;
  for (int i = 0; i < beeps; i++) {
    digitalWrite(PIN_BUZZER, HIGH); vTaskDelay(pdMS_TO_TICKS(onMs));
    digitalWrite(PIN_BUZZER, LOW);  vTaskDelay(pdMS_TO_TICKS(120));
  }
}

// Helper gambar (dipanggil saat xOledMutex dipegang)
#if USE_OLED
static void hdr(const char* left, const char* right = "") {
  oled.clearDisplay();
  oled.setTextSize(1);
  oled.setTextColor(SSD1306_WHITE);
  oled.setCursor(0, 4); oled.print(left);
  int rx = OLED_W - (int)strlen(right) * 6;
  if (right[0]) { oled.setCursor(rx < 0 ? 0 : rx, 4); oled.print(right); }
  oled.drawLine(0, 15, OLED_W - 1, 15, SSD1306_WHITE);
}
static void line(int y, const char* s) { oled.setCursor(0, y); oled.print(s); }
static void footer(const char* s) { line(56, s); }

static void drawBar(int y, uint8_t pct) {
  if (pct > 100) pct = 100;
  oled.drawRect(0, y, 92, 9, SSD1306_WHITE);
  oled.fillRect(2, y + 2, (88 * pct) / 100, 5, SSD1306_WHITE);
  oled.setCursor(98, y + 1); oled.printf("%3u%%", pct);
}
#endif

// Persentase progres per fase (fase BLE bertambah halus selama scan BLE)
static uint8_t phasePercent(Phase_t p, uint32_t msInPhase) {
  bool bleOnly = (g_mode == MODE_BLE_ONLY);
  switch (p) {
    case PH_WIFI: return 8;
    case PH_PORT: return 20;
    case PH_HTTP: return 40;
    case PH_MQTT: return 58;
    case PH_BLE: {
      uint8_t base = bleOnly ? 10 : 70, span = bleOnly ? 80 : 22;
      uint32_t full = BLE_SCAN_SECONDS * 1000UL + 2000;
      return base + (uint8_t)(span * min(msInPhase, full) / full);
    }
    case PH_SCORING: return 97;
    default: return 100;
  }
}
static const char* phaseStep(Phase_t p) {
  if (g_mode == MODE_BLE_ONLY) return p == PH_SCORING ? "Skor & kirim MQTT" : "Step 1/1: BLE";
  switch (p) {
    case PH_WIFI: case PH_PORT: return "Step 1/3: WiFi & Port";
    case PH_HTTP: case PH_MQTT: return "Step 2/3: HTTP & MQTT";
    case PH_BLE:                return "Step 3/3: BLE";
    default:                    return "Skor & kirim MQTT";
  }
}

// Render tiap layar
struct View {
  UiState_t st; uint8_t page, nFail, failIdx[OWASP_SLOTS], pct, lastScore;
  Phase_t phase; const AuditReport_t* r;
};

static void render(const View& v) {
#if USE_OLED
  char a[24], b[24];
  bool mq = cloudConnected();
  switch (v.st) {
    case UI_STANDBY:
      hdr("AUDITORE", WiFi.status() != WL_CONNECTED ? "WiFi:OFF" : (mq ? "MQTT:OK" : "MQTT:OFF"));
      snprintf(a, sizeof(a), "Tgt : %s", g_targetIp);                       line(20, a);
      snprintf(a, sizeof(a), "Mode: %s", g_mode == MODE_FULL ? "FULL AUDIT" : "BLE ONLY"); line(30, a);
      if (v.lastScore <= 100) snprintf(a, sizeof(a), "Last: %u/100", v.lastScore);
      else                    snprintf(a, sizeof(a), "Last: --/100");
      line(40, a);
      if (g_muted) { oled.setCursor(98, 40); oled.print("MUTE"); }
      footer("[B1]Scan  [B2]Mode");
      break;

    case UI_SCANNING:
      hdr("AUDIT BERJALAN...", g_mode == MODE_FULL ? "" : "BLE");
      line(20, phaseStep(v.phase));
      drawBar(31, v.pct);
      snprintf(a, sizeof(a), "Temuan FAIL: %u", v.nFail);                   line(44, a);
      footer(g_muted ? "[B1]Batal [B2]Unmute" : "[B1]Batal  [B2]Mute");
      break;

    case UI_SUMMARY: {
      snprintf(a, sizeof(a), "SKOR %3u/100", v.r->score);
      hdr(a, v.r->risk ? v.r->risk : "");
      for (int i = 0; i < 3; i++) {
        for (int col = 0; col < 2; col++) {
          const CategoryResult_t& c = v.r->cat[CODES[i + col * 3]];
          oled.setCursor(col ? 68 : 0, 19 + i * 9);
          oled.printf("%s:%s", LBL[i + col * 3], !c.tested ? "SKIP" : (c.pass ? "PASS" : "FAIL"));
        }
      }
      snprintf(a, sizeof(a), "%s %.1f s", v.phase == PH_TIMEOUT ? "Parsial," : "Waktu", v.r->durationMs / 1000.0f);
      line(46, a);
      snprintf(b, sizeof(b), "%s %s", g_reportSent ? "MQTT:Sent" : (mq ? "MQTT:..." : "MQTT:OFF "),
               v.nFail ? "[B2]Detail" : "[B2]Menu");
      footer(b);
      break;
    }

    case UI_DETAIL: {
      uint8_t i = v.failIdx[v.page];
      const CategoryResult_t& c = v.r->cat[CODES[i]];
      snprintf(a, sizeof(a), "DETAIL FAIL %u/%u", v.page + 1, v.nFail);
      hdr(a);
      snprintf(a, sizeof(a), "%s %s", LBL[i], NAMA[i]);                     line(19, a);
      // detail temuan dipotong jadi 2 baris x 21 karakter
      size_t n = strlen(c.detail);
      snprintf(a, sizeof(a), "%.21s", c.detail);                            line(29, a);
      if (n > 21) { snprintf(a, sizeof(a), "%.21s", c.detail + 21);         line(38, a); }
      snprintf(a, sizeof(a), "Penalti: -%u poin", c.penalty);               line(47, a);
      footer(v.page + 1 < v.nFail ? "[B2]Lanjut [B1]Scan" : "[B2]Menu   [B1]Scan");
      break;
    }

    case UI_TIMEOUT:
      hdr("SCAN TIMEOUT!");
      line(22, "Target tak merespons");
      line(32, "Cek daya ESP32 #2");
      line(42, "atau jarak WiFi/BLE.");
      footer("[B1]Ulangi [B2]Hasil");
      break;

    case UI_CANCELLED:
      hdr("AUDIT DIBATALKAN");
      line(26, "Dihentikan tombol B1");
      line(38, "Kembali ke menu...");
      break;

    case UI_DISCOVER:
      hdr("DISCOVERY", "pasif");
      line(22, "Mencari perangkat");
      line(32, "di sekitar...");
      line(44, "WiFi / BLE / mDNS");
      break;

    case UI_DEVLIST: {
      uint8_t total = discCount();
      snprintf(a, sizeof(a), "PERANGKAT %u", total);
      hdr(a, "temuan");
      static const char srcCh[] = { 'W', 'B', 'M' };
      uint8_t start = v.page * 3; // 3 perangkat per halaman
      for (uint8_t row = 0; row < 3; row++) {
        uint8_t di = start + row;
        if (di >= total) break;
        const DiscDevice_t* d = discGet(di);
        if (!d) break;
        char mark = d->isKnownTarget ? '*' : (d->openOrDefault ? '!' : ' ');
        char allowed = (d->ip[0] && wlAllows(d->ip)) ? '+' : ' ';
        snprintf(a, sizeof(a), "%c%c%.14s", srcCh[d->source <= 2 ? d->source : 0], mark, d->name);
        oled.setCursor(0, 19 + row * 9); oled.print(a);
        if (allowed == '+') { oled.setCursor(120, 19 + row * 9); oled.print("+"); }
      }
      footer("[B2]Lainnya [B1]Menu");
      break;
    }
  }
  oled.display();
#endif
}

// Sidik jari isi layar gambar ulang hanya bila berubah (dirty flag)
static uint32_t viewSig(const View& v) {
  uint32_t h = 2166136261u;
  auto mix = [&](uint32_t x) { h = (h ^ x) * 16777619u; };
  mix(v.st); mix(v.page); mix(v.nFail); mix(v.pct); mix(v.lastScore); mix(v.phase);
  mix(v.r->score); mix(g_mode); mix(g_muted); mix(g_reportSent); mix(cloudConnected());
  mix(WiFi.status() == WL_CONNECTED); mix(discCount()); mix(wlCount());
  for (const char* p = g_targetIp; *p; p++) mix(*p);
  return h;
}

// API untuk task lain
void uiInit() {
  pinMode(PIN_LED_GREEN, OUTPUT);
  pinMode(PIN_LED_YELLOW, OUTPUT);
  pinMode(PIN_LED_RED, OUTPUT);
  pinMode(PIN_BUZZER, OUTPUT);
  digitalWrite(PIN_BUZZER, LOW);
  xOledMutex = xSemaphoreCreateMutex();

#if USE_OLED
  Wire.begin(PIN_OLED_SDA, PIN_OLED_SCL);
  oledOk = oled.begin(SSD1306_SWITCHCAPVCC, OLED_ADDR);
  if (oledOk) { // splash singkat saat boot
    hdr("IoT SECURITY", "AUDITORE");
    line(24, "Kelompok 16");
    line(36, "Menyiapkan WiFi...");
    oled.display();
  } else {
    Serial.println(F("[UI] OLED tidak terdeteksi, tampilan dialihkan ke Serial"));
  }
#endif
}

void uiModeButton() { s_btnMode = true; }

void uiShowSleepScreen() {
#if USE_OLED
  if (!oledOk) return;
  s_sleeping = true;
  xSemaphoreTake(xOledMutex, portMAX_DELAY);
  hdr("MODE HEMAT DAYA");
  line(22, "Masuk Light Sleep");
  line(38, "Tekan [B1] untuk");
  line(48, "membangunkan...");
  oled.display();
  xSemaphoreGive(xOledMutex);
  vTaskDelay(pdMS_TO_TICKS(2000));
  xSemaphoreTake(xOledMutex, portMAX_DELAY);
  oled.ssd1306_command(SSD1306_DISPLAYOFF); // panel mati saat sleep (hemat daya)
  xSemaphoreGive(xOledMutex);
#endif
}

void uiWake() {
#if USE_OLED
  if (oledOk) {
    xSemaphoreTake(xOledMutex, portMAX_DELAY);
    oled.ssd1306_command(SSD1306_DISPLAYON);
    xSemaphoreGive(xOledMutex);
  }
#endif
  s_wakeReset = true;
  s_sleeping = false;
}

// Task UI (Core 1, prioritas rendah)
static bool isActive(Phase_t p) { return p != PH_IDLE && p != PH_DONE && p != PH_TIMEOUT; }

void taskLocalUI(void* pv) {
  UiState_t st = UI_STANDBY;
  Phase_t lastPhase = PH_IDLE;
  uint32_t tState = millis(), tPhase = millis();
  uint8_t page = 0, lastScore = 255;
  uint32_t lastSig = 0;
  vTaskDelay(pdMS_TO_TICKS(1200)); // biarkan splash terlihat

  for (;;) {
    Phase_t p = g_phase;
    AuditReport_t snap;
    reportSnapshot(snap);

    // Daftar kategori FAIL (untuk layar detail & hitungan)
    View v{};
    for (int i = 0; i < OWASP_SLOTS; i++) {
      const CategoryResult_t& c = snap.cat[CODES[i]];
      if (c.tested && !c.pass) v.failIdx[v.nFail++] = i;
    }

    // transisi dari fase koordinator
    if (p != lastPhase) {
      tPhase = millis();
      if (p == PH_DISCOVER)             { st = UI_DISCOVER; tState = millis(); }
      else if (lastPhase == PH_DISCOVER && p == PH_IDLE) { // discovery selesai
        st = discCount() ? UI_DEVLIST : UI_STANDBY; page = 0; tState = millis();
      }
      else if (isActive(p) && !isActive(lastPhase)) { st = UI_SCANNING; tState = millis(); }
      else if (p == PH_DONE)    { st = UI_SUMMARY; lastScore = snap.score; tState = millis(); }
      else if (p == PH_TIMEOUT) { st = UI_TIMEOUT; lastScore = snap.score; tState = millis(); }
      else if (p == PH_IDLE && isActive(lastPhase)) { st = UI_CANCELLED; tState = millis(); }
      lastPhase = p;
    }
    if (s_wakeReset) { s_wakeReset = false; st = UI_STANDBY; lastSig = 0; }

    // tombol MODE (tekan singkat)
    if (s_btnMode) {
      s_btnMode = false;
      tState = millis();
      switch (st) {
        case UI_STANDBY:
          g_mode = (g_mode == MODE_FULL) ? MODE_BLE_ONLY : MODE_FULL;
          Serial.printf("[BTN] Mode audit: %s\n", g_mode == MODE_FULL ? "FULL" : "BLE-ONLY");
          break;
        case UI_SCANNING:
          g_muted = !g_muted;
          Serial.printf("[BTN] Mute buzzer %s\n", g_muted ? "ON" : "OFF");
          break;
        case UI_SUMMARY:  if (v.nFail) { st = UI_DETAIL; page = 0; } else st = UI_STANDBY; break;
        case UI_DETAIL:   if (++page >= v.nFail) st = UI_STANDBY; break;
        case UI_TIMEOUT:  st = UI_SUMMARY; break;
        case UI_DEVLIST: { // halaman berikut; habis -> menu
          uint8_t pages = (discCount() + 2) / 3;
          if (++page >= pages) { st = UI_STANDBY; page = 0; }
          break;
        }
        default: break;
      }
    }

    // perpindahan otomatis
    uint32_t inState = millis() - tState;
    if (st == UI_TIMEOUT   && inState > 4000)  st = UI_SUMMARY;
    if (st == UI_CANCELLED && inState > 1500)  st = UI_STANDBY;
    if (st == UI_DETAIL    && inState > 10000) st = UI_SUMMARY;
    if (st == UI_DETAIL    && page >= v.nFail) { st = UI_SUMMARY; page = 0; }
    if (st == UI_DEVLIST   && inState > 20000) { st = UI_STANDBY; page = 0; } // auto kembali

    // LED
    if (isActive(p))                          ledAll(false, (millis() / 250) % 2, false); // kuning berkedip
    else if (p == PH_DONE || p == PH_TIMEOUT) ledShowScore(snap.score);
    else                                      ledAll(false, false, false);

    // gambar ulang bila berubah
    v.st = st; v.page = page; v.phase = p; v.r = &snap; v.lastScore = lastScore;
    v.pct = (st == UI_SCANNING) ? phasePercent(p, millis() - tPhase) : 0;
    uint32_t sig = viewSig(v);
    if (sig != lastSig && !s_sleeping) {
      lastSig = sig;
      if (oledOk) {
        xSemaphoreTake(xOledMutex, portMAX_DELAY);
        render(v);
        xSemaphoreGive(xOledMutex);
      } else if (st != UI_SCANNING) {
        Serial.printf("[UI] Layar: %s\n", UI_NAMES[st]);
      }
    }
    vTaskDelay(pdMS_TO_TICKS(120));
  }
}
