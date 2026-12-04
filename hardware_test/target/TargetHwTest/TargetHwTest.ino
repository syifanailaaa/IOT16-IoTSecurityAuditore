// =====================================================================
//  TargetHwTest.ino — Tes rangkaian ESP32 #2 (SmartNode) SEBELUM firmware utama
//  Kelompok 16 — IoT Security Auditore
//
//  Saat boot: LED Merah lalu Hijau menyala bergantian (cek LED).
//  Lalu tiap 300 ms Serial Monitor (115200) menampilkan:
//   - Saklar mode (GPIO34): RENTAN (LOW) -> LED merah | AMAN (HIGH) -> LED hijau
//   - LDR (GPIO35): nilai ADC 0-4095 (tutup LDR dengan jari -> nilai turun)
//   - GPIO13 = sumber 3,3V sensor (baris kiri board tidak punya pin 3V3)
//   - SW-420 (GPIO32): ketuk modul -> "GETAR!" dan kedua LED berkedip
// =====================================================================
#include <Arduino.h>

#define PIN_MODE_SWITCH 34
#define PIN_LDR         35
#define PIN_SENSOR_PWR  13   // OUTPUT HIGH = sumber 3,3V sensor (rail +)
#define PIN_SW420       32
#define PIN_LED_RED     25
#define PIN_LED_GREEN   26

volatile bool vibration = false;
void IRAM_ATTR onVibration() { vibration = true; }

void setup() {
  Serial.begin(115200);
  delay(300);
  Serial.println(F("\n=== Tes Hardware ESP32 #2 (SmartNode) ==="));

  pinMode(PIN_SENSOR_PWR, OUTPUT);   // nyalakan rail + sensor dulu
  digitalWrite(PIN_SENSOR_PWR, HIGH);
  delay(20);
  pinMode(PIN_MODE_SWITCH, INPUT);   // pull-up 10k eksternal wajib
  pinMode(PIN_SW420, INPUT);
  pinMode(PIN_LED_RED, OUTPUT);
  pinMode(PIN_LED_GREEN, OUTPUT);
  analogReadResolution(12);
  attachInterrupt(digitalPinToInterrupt(PIN_SW420), onVibration, RISING);

  digitalWrite(PIN_LED_RED, HIGH);   delay(700); digitalWrite(PIN_LED_RED, LOW);
  digitalWrite(PIN_LED_GREEN, HIGH); delay(700); digitalWrite(PIN_LED_GREEN, LOW);
  Serial.println(F("Geser saklar, tutup LDR, dan ketuk SW-420 untuk tes."));
}

void loop() {
  bool aman = digitalRead(PIN_MODE_SWITCH) == HIGH;
  int ldr = analogRead(PIN_LDR);

  if (vibration) {
    vibration = false;
    Serial.println(F(">>> GETAR! (SW-420 OK)"));
    for (int i = 0; i < 6; i++) {
      digitalWrite(PIN_LED_RED, i % 2); digitalWrite(PIN_LED_GREEN, !(i % 2)); delay(100);
    }
  }

  digitalWrite(PIN_LED_RED, !aman);
  digitalWrite(PIN_LED_GREEN, aman);
  Serial.printf("Saklar: %-6s | LDR: %4d (%3d%%) | SW-420 DO: %d\n",
                aman ? "AMAN" : "RENTAN", ldr, ldr * 100 / 4095, digitalRead(PIN_SW420));
  delay(300);
}
