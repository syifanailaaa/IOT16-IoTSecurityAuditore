// auditor_ui.h Output lokal OLED I2C, LED R/Y/G, Active Buzzer
// Rancangan layar docs/OLED_UI.md
#pragma once
#include "auditor_types.h"

void uiInit();
void taskLocalUI(void* pv); // state machine layar + LED sesuai fase/skor
void buzzerPattern(uint8_t score); // pola bunyi sesuai klasifikasi risiko
void ledShowScore(uint8_t score);

void uiModeButton(); // tombol MODE ditekan singkat (aksi tergantung layar)
void uiShowSleepScreen(); // layar "hemat daya" 2 dtk lalu panel OLED dimatikan
void uiWake(); // nyalakan panel lagi setelah bangun dari light sleep
