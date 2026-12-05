// target_mqtt.h Wi-Fi (STA + SoftAP) & MQTT SmartNode (Modul 7)
#pragma once
#include <Arduino.h>

void wifiInitTarget(); // STA ke hotspot + SoftAP (dicek Auditor untuk I9)
void taskMqttClient(void* pv); // jaga koneksi, kirim data sensor, state, alert
