// =====================================================================
//  AuditorHwTest.ino — Tes rangkaian ESP32 #1 (Auditor) SEBELUM firmware utama
//  Kelompok 16 — IoT Security Auditore
//
//  Urutan otomatis saat boot:
//   1) Scan I2C -> harus menemukan OLED di 0x3C
//   2) LED Hijau, Kuning, Merah menyala bergantian
//   3) Buzzer bunyi 2x
//  Lalu mode interaktif:
//   - Tekan START (GPIO4)  -> LED hijau + 1 beep
//   - Tekan MODE  (GPIO23) -> LED kuning + 1 beep
//   Status tombol tampil di OLED & Serial Monitor (115200).
// =====================================================================
#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

#define PIN_BTN_START  4 
#define PIN_BTN_MODE   23
#define PIN_LED_GREEN  19
#define PIN_LED_YELLOW 18
#define PIN_LED_RED    17   // label board: TX2
#define PIN_BUZZER     16   // label board: RX2
#define PIN_SDA        21
#define PIN_SCL        22

Adafruit_SSD1306 oled(128, 64, &Wire, -1);
bool oledOk = false;

void beep(int ms) {
  digitalWrite(PIN_BUZZER, HIGH); delay(ms);
  digitalWrite(PIN_BUZZER, LOW);  delay(120);
}

void show(const char* l1, const char* l2) {
  Serial.printf("%s | %s\n", l1, l2);
  if (!oledOk) return;
  oled.clearDisplay();
  oled.setTextColor(SSD1306_WHITE);   // wajib: tanpa ini teks tidak tergambar
  oled.setTextSize(1); oled.setCursor(0, 0);
  oled.println(F("TES HARDWARE ESP32 #1"));
  oled.setTextSize(2); oled.setCursor(0, 20); oled.println(l1);
  oled.setTextSize(1); oled.setCursor(0, 48); oled.println(l2);
  oled.display();
}

void setup() {
  Serial.begin(115200);
  delay(300);
  Serial.println(F("\n=== Tes Hardware ESP32 #1 (Auditor) ==="));

  pinMode(PIN_LED_GREEN, OUTPUT);
  pinMode(PIN_LED_YELLOW, OUTPUT);
  pinMode(PIN_LED_RED, OUTPUT);
  pinMode(PIN_BUZZER, OUTPUT);
  pinMode(PIN_BTN_START, INPUT_PULLUP);
  pinMode(PIN_BTN_MODE, INPUT_PULLUP);

  // 1) Scan I2C
  Wire.begin(PIN_SDA, PIN_SCL);
  int found = 0;
  for (uint8_t a = 1; a < 127; a++) {
    Wire.beginTransmission(a);
    if (Wire.endTransmission() == 0) { Serial.printf("[I2C] Perangkat di 0x%02X\n", a); found++; }
  }
  if (found == 0) Serial.println(F("[I2C] TIDAK ADA perangkat -> cek kabel SDA/SCL/VCC/GND OLED"));
  oledOk = oled.begin(SSD1306_SWITCHCAPVCC, 0x3C);
  Serial.println(oledOk ? F("[OLED] OK") : F("[OLED] GAGAL init (alamat bukan 0x3C?)"));
  if (oledOk) {                       // tes piksel: layar putih penuh 1 detik
    Serial.println(F("[OLED] Layar harus PUTIH penuh 1 detik"));
    oled.fillScreen(SSD1306_WHITE); oled.display(); delay(1000);
  }

  // 2) LED bergantian
  const int leds[3] = { PIN_LED_GREEN, PIN_LED_YELLOW, PIN_LED_RED };
  const char* names[3] = { "HIJAU", "KUNING", "MERAH" };
  for (int i = 0; i < 3; i++) {
    show(names[i], "LED harus menyala");
    digitalWrite(leds[i], HIGH); delay(700); digitalWrite(leds[i], LOW);
  }

  // 3) Buzzer
  show("BUZZER", "harus bunyi 2x");
  beep(200); beep(200);

  show("SIAP", "Tekan START / MODE");
}

void loop() {
  static bool lastStart = HIGH, lastMode = HIGH;
  static uint32_t tStart = 0, tMode = 0;     // waktu tekan terakhir (debounce 250 ms)
  static int nStart = 0, nMode = 0;          // jumlah tekanan
  char buf[24];
  bool s = digitalRead(PIN_BTN_START);
  bool m = digitalRead(PIN_BTN_MODE);

  if (s == LOW && lastStart == HIGH && millis() - tStart > 250) {
    tStart = millis();
    snprintf(buf, sizeof(buf), "GPIO4 tekan ke-%d", ++nStart);
    show("START", buf);
    digitalWrite(PIN_LED_GREEN, HIGH); beep(80);
  }
  if (m == LOW && lastMode == HIGH && millis() - tMode > 250) {
    tMode = millis();
    snprintf(buf, sizeof(buf), "GPIO23 tekan ke-%d", ++nMode);
    show("MODE", buf);
    digitalWrite(PIN_LED_YELLOW, HIGH); beep(80);
  }
  if (s == HIGH && lastStart == LOW) digitalWrite(PIN_LED_GREEN, LOW);
  if (m == HIGH && lastMode == LOW) digitalWrite(PIN_LED_YELLOW, LOW);

  lastStart = s; lastMode = m;
  delay(20);   // debounce sederhana
}
