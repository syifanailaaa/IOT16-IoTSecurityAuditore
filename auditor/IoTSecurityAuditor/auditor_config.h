// auditor_config.h Konfigurasi ESP32 #1 (IoT Security Auditore)
// Proyek Akhir IoT 2026 Kelompok 16
// CATATAN ETIKA Alat ini HANYA untuk audit defensif/edukasi terhadap
// perangkat testbed milik kelompok sendiri (ESP32 #2). Semua pemeriksaan
// dibatasi oleh whitelist di bawah agar tidak menyentuh jaringan/perangkat
// lain. Jangan arahkan ke perangkat milik pihak lain.
#pragma once

// Wi-Fi (hotspot HP yang sama dengan Target & laptop)
#define WIFI_SSID        "GANTI_SSID_HOTSPOT"
#define WIFI_PASS        "GANTI_PASSWORD_HOTSPOT"

// MQTT Broker (harus sama dengan Target)
#define USE_LOCAL_MOSQUITTO   0
#if USE_LOCAL_MOSQUITTO
  #define MQTT_HOST      "GANTI_IP_LAPTOP"   // IP laptop Mosquitto + Node-RED
#else
  #define MQTT_HOST      "broker.hivemq.com"
#endif
#define MQTT_PORT        1883
#define MQTT_USER        ""
#define MQTT_PASS        ""

// Topik laporan audit (pub) & perintah remote (sub)
#define TOPIC_REPORT     "iot16/auditore/report"
#define TOPIC_COMMAND    "iot16/auditore/command"
#define TOPIC_STATUS     "iot16/auditore/status"
#define TOPIC_DISCOVERY  "iot16/auditore/discovery" // pub daftar perangkat hasil scan pasif
#define TOPIC_WHITELIST  "iot16/auditore/whitelist" // pub daftar IP yang diizinkan diaudit
// Topik milik Target yang ikut dipantau Auditor
#define TOPIC_TGT_ANNOUNCE "iot16/smartnode/announce" // IP & BSSID target (sumber whitelist dinamis)
#define TOPIC_TGT_SENSOR   "iot16/smartnode/sensor" // untuk uji I7 (plaintext vs terenkripsi)

// WHITELIST TARGET WAJIB. Auditor menolak memindai apa pun di luar ini.
// IP target di jaringan hotspot. Diisi otomatis dari TOPIC_TGT_ANNOUNCE,
// tetapi fallback statis ini dipakai bila announce belum diterima.
#define TARGET_IP_FALLBACK   "192.168.4.1" // IP SoftAP target (umum untuk AP ESP32)
// Pola SSID milik target yang boleh dinilai untuk I9 (lihat target_config.h)
#define TARGET_SSID_VULN     "SmartNode_Default"
#define TARGET_SSID_SECURE   "SN-Kel16-Lab"
// Prefix nama BLE target yang boleh diaudit (I6/I7)
#define TARGET_BLE_PREFIX_A  "SN_Owner" // nama BLE Mode Rentan
#define TARGET_BLE_PREFIX_B  "SmartNode" // nama BLE Mode Aman
#define TARGET_BLE_SERVICE   "6b1f1600-1616-4c16-9a16-16a0d17a0000"

// Daftar port yang diperiksa (I2)
// Hanya port umum IoT; probe berupa TCP connect singkat (bukan serangan).
static const uint16_t AUDIT_PORTS[] = { 23, 80, 1883, 8080, 8266 };
#define AUDIT_PORTS_COUNT (sizeof(AUDIT_PORTS)/sizeof(AUDIT_PORTS[0]))

// Daftar kredensial uji (I1)
// Daftar pendek kredensial bawaan pabrik yang lazim, untuk membuktikan
// perangkat testbed menerima login lemah. Tidak ada brute-force.
struct Credential { const char* user; const char* pass; };
static const Credential AUDIT_CREDS[] = {
  { "admin", "admin" }, { "admin", "1234" }, { "admin", "password" },
  { "root",  "root"  }, { "user",  "user"  },
};
#define AUDIT_CREDS_COUNT (sizeof(AUDIT_CREDS)/sizeof(AUDIT_CREDS[0]))

// Pin ESP32 #1 (lihat docs/WIRING.md)
// Semua pin di baris kanan board (sisi 3V3) agar ESP32 bisa ditancap di breadboard
// yang sama dengan komponennya. Urutan pin = urutan komponen -> kabel tidak bersilangan.
#define PIN_BTN_START     4 // Start Audit / Wakeup (RTC GPIO, INPUT_PULLUP, ISR)
#define PIN_BTN_MODE     23 // Mode (Full/BLE-only) tekan singkat; Mute tekan lama
#define PIN_LED_GREEN    19 // SECURE
#define PIN_LED_YELLOW   18 // WARNING
#define PIN_LED_RED      17 // CRITICAL (label board TX2)
#define PIN_BUZZER       16 // Active buzzer (label board RX2)
#define PIN_OLED_SDA     21
#define PIN_OLED_SCL     22

#define USE_OLED         1 // 0 = output hanya ke Serial (jika OLED belum terpasang)
#define OLED_ADDR        0x3C
#define OLED_W           128
#define OLED_H           64

// Penalti skor OWASP (lihat SecAudit-ESP.md)
#define PENALTY_I1   20 // Weak/Default Password (Critical)
#define PENALTY_I2   15 // Insecure Network Services (High)
#define PENALTY_I3   20 // Insecure Ecosystem Interfaces (Critical)
#define PENALTY_I6   10 // Insufficient Privacy (Medium)
#define PENALTY_I7   20 // Insecure Data Transfer (Critical)
#define PENALTY_I9   15 // Insecure Default Settings (High)

// Timeout & timer
#define CONNECT_TIMEOUT_MS   1500 // timeout TCP connect per port (hotspot HP lebih lambat)
#define HTTP_TIMEOUT_MS      2500
#define NET_PHASE_TIMEOUT_MS 40000 // batas fase jaringan (xScanTimeoutTimer one-shot)
#define BLE_PHASE_TIMEOUT_MS 30000 // batas fase BLE (scan 5 s + probe GATT maks 12 s)
#define GATT_PROBE_MS        8000 // batas connect+baca GATT sebelum koneksi diputus paksa
#define MQTT_SNIFF_MS        7000 // tunggu data sensor (target publish tiap 3 s)
#define SCAN_TIMEOUT_MS      NET_PHASE_TIMEOUT_MS
#define MQTT_SOCKET_TIMEOUT_S 3 // PubSubClient menunggu CONNACK tanpa yield, jaga < watchdog 5 s
#define IDLE_SLEEP_MS        60000 // xIdleSleepTimer -> light sleep
#define BLE_SCAN_SECONDS     5
#define LONGPRESS_MS         1000 // tekan lama tombol Mode = Mute

#define DEVICE_ID        "AUDITORE-IOT16"
