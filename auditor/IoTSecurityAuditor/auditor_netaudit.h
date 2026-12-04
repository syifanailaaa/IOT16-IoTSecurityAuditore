// auditor_netaudit.h Modul audit jaringan (I9, I2, I1, I3, I7-MQTT)
// Semua fungsi mengirim AuditFinding_t ke xFindingQueue.
#pragma once
#include "auditor_types.h"

bool whitelistAllowsIp(const char* ip); // true jika ip = target yang diizinkan
void auditWifiDefaults(); // I9 Wi-Fi Open / SSID default
void auditOpenPorts(); // I2 TCP connect probe port umum IoT
void auditHttpAuthAndApi(); // I1 + I3 kredensial default & API tanpa auth
void auditMqttPlaintext(); // I7 data MQTT terbaca plaintext?
