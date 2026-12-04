// =====================================================================
//  target_config.h — Konfigurasi ESP32 #2 (SmartNode Testbed)
//  Proyek Akhir IoT 2026 — Kelompok 16 — IoT Security Auditore
//  WAJIB DIEDIT sebelum upload: WIFI_SSID, WIFI_PASS, (opsional) MQTT.
// =====================================================================
#pragma once

// ---------------- Wi-Fi (hotspot HP yang sama dengan Auditor & laptop) ----------------
#define WIFI_SSID        "GANTI_SSID_HOTSPOT"
#define WIFI_PASS        "GANTI_PASSWORD_HOTSPOT"

// ---------------- MQTT Broker ----------------
// 0 = broker publik HiveMQ (default, sama seperti Modul 7)
// 1 = Mosquitto lokal di laptop (lihat nodered/mosquitto/README.md)
#define USE_LOCAL_MOSQUITTO   0
#if USE_LOCAL_MOSQUITTO
  #define MQTT_HOST      "192.168.43.100"   // IP laptop yang menjalankan Mosquitto
#else
  #define MQTT_HOST      "broker.hivemq.com"
#endif
#define MQTT_PORT        1883
#define MQTT_USER        ""                 // kosongkan jika broker tanpa login
#define MQTT_PASS        ""

// Topik MQTT target (prefix "iot16/" agar unik di broker publik)
#define TOPIC_ANNOUNCE   "iot16/smartnode/announce"  // retained: IP & BSSID target (untuk whitelist Auditor)
#define TOPIC_SENSOR     "iot16/smartnode/sensor"    // data sensor LDR (plaintext / terenkripsi)
#define TOPIC_STATE      "iot16/smartnode/state"     // status mode untuk dashboard (BUKAN dipakai Auditor)
#define TOPIC_ALERT      "iot16/smartnode/alert"     // tamper alert (I10)

#define DEVICE_ID        "SMARTNODE-IOT16"

// ---------------- Pin (lihat docs/WIRING.md) ----------------
// Semua pin di baris kiri board (sisi ADC1) agar ESP32 bisa ditancap di breadboard
// yang sama dengan komponennya. Baris kiri tidak punya pin 3V3, jadi GPIO13 dipakai
// sebagai sumber 3,3V untuk sensor (arus total < 10 mA, aman untuk GPIO).
#define PIN_SENSOR_PWR   13   // OUTPUT HIGH = rail + sensor (pull-up saklar, LDR, SW-420)
#define PIN_MODE_SWITCH  34   // Slide switch + pull-up eksternal 10k. LOW = Rentan, HIGH = Aman
#define PIN_LDR          35   // LDR + 10k voltage divider (ADC1, aman saat Wi-Fi aktif)
#define PIN_SW420        32   // DO sensor getar SW-420 (opsional, I10)
#define PIN_LED_RED      25   // LED merah = Mode Rentan
#define PIN_LED_GREEN    26   // LED hijau = Mode Aman

#define SW420_ACTIVE_HIGH 1   // Kebanyakan modul SW-420: DO = HIGH saat ada getaran

// ---------------- SoftAP target (dicek Auditor untuk I9) ----------------
#define AP_SSID_DEFAULT  "SmartNode_Default"     // Mode Rentan: SSID bawaan pabrik + OPEN
#define AP_SSID_SECURE   "SN-Kel16-Lab"          // Mode Aman: SSID non-default
#define AP_PASS_SECURE   "Sn#16-Hardened!2026"   // Mode Aman: WPA2-PSK (min 8 karakter)

// ---------------- Kredensial HTTP & Telnet ----------------
#define DEFAULT_USER     "admin"                 // Mode Rentan: kredensial bawaan (I1)
#define DEFAULT_PASS     "admin"
#define STRONG_USER      "sn_operator"           // Mode Aman: kredensial unik & kuat
#define STRONG_PASS      "K3l16#Aud1t-Strong"
#define MAX_LOGIN_FAIL   3                       // Mode Aman: lockout setelah 3x gagal
#define LOCKOUT_MS       60000

// Rate limit API (Mode Aman, I3): maksimal N request per jendela waktu
#define RATE_LIMIT_MAX       5
#define RATE_LIMIT_WINDOW_MS 2000

// ---------------- Data "pribadi" palsu untuk simulasi kebocoran (I6) ----------------
#define FAKE_OWNER       "Budi Santoso"
#define FAKE_EMAIL       "budi.santoso@contoh.id"
#define FAKE_PHONE       "0812-0000-1616"
#define FAKE_LOCATION    "Kamar 12, Asrama UI"

// ---------------- BLE ----------------
#define BLE_SERVICE_UUID   "6b1f1600-1616-4c16-9a16-16a0d17a0000"
#define BLE_CHAR_SENSOR    "6b1f1601-1616-4c16-9a16-16a0d17a0000"
#define BLE_CHAR_CONTROL   "6b1f1602-1616-4c16-9a16-16a0d17a0000"
#define BLE_NAME_VULN      "SN_Owner_Budi"      // nama BLE yang membocorkan identitas pemilik
#define BLE_NAME_SECURE    "SmartNode"          // nama generik
#define BLE_PASSKEY        161626               // passkey 6 digit (Mode Aman, MITM protection)

// ---------------- Enkripsi payload MQTT (Mode Aman, I7) ----------------
// AES-128 (mbedtls bawaan core ESP32). Kunci 16 byte, hanya diketahui pemilik.
#define MQTT_AES_KEY     "Kel16-AES-Key!!!"

// ---------------- Interval ----------------
#define SENSOR_PUBLISH_MS   3000
#define STATE_PUBLISH_MS    10000
#define TAMPER_LOCK_MS      30000
