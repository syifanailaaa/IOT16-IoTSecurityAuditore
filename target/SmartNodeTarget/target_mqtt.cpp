// target_mqtt.cpp Wi-Fi STA + SoftAP dan MQTT client SmartNode
// Mode Rentan SoftAP OPEN "SmartNode_Default" (I9),
// data sensor dikirim plaintext JSON ke broker (I7).
// Mode Aman SoftAP WPA2 dengan SSID non-default,
// data sensor dienkripsi AES-128-CTR sebelum dikirim.
#include <WiFi.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include "mbedtls/aes.h"
#include "target_mqtt.h"
#include "target_state.h"
#include "target_ble.h"
#include "target_config.h"

static WiFiClient netClient;
static PubSubClient mqtt(netClient);
volatile bool g_tamperEventPending = false;

// Diagnosa Wi-Fi tampilkan ALASAN gagal + apakah hotspot terlihat
static volatile uint8_t s_wifiReason = 0; // kode alasan putus terakhir

static const char* wifiReasonText(uint8_t r) {
  switch (r) {
    case 0:   return "belum ada percobaan";
    case 2: case 15: case 204: return "password salah / handshake gagal";
    case 202: return "autentikasi ditolak (password salah atau hotspot WPA3-only)";
    case 201: return "hotspot TIDAK ditemukan (nama beda, mati, atau pita 5 GHz)";
    case 203: return "asosiasi gagal (hotspot penuh / batas perangkat)";
    case 200: return "sinyal hilang (beacon timeout)";
    default:  return "lainnya";
  }
}

static void wifiDiagnose() {
  Serial.printf("[WIFI] Alasan gagal: kode %u = %s\n", s_wifiReason, wifiReasonText(s_wifiReason));
  int n = WiFi.scanNetworks();
  bool found = false;
  Serial.printf("[WIFI] Jaringan 2,4 GHz yang terlihat (%d):\n", n);
  for (int i = 0; i < n; i++) {
    bool same = WiFi.SSID(i) == WIFI_SSID;
    found |= same;
    if (i < 10 || same)
      Serial.printf("   %s '%s'  RSSI %d dBm  ch %d  %s\n", same ? ">>" : "  ", WiFi.SSID(i).c_str(),
                    WiFi.RSSI(i), WiFi.channel(i),
                    WiFi.encryptionType(i) == WIFI_AUTH_WPA3_PSK ? "WPA3 (tidak didukung, ubah ke WPA2)" : "");
  }
  if (!found)
    Serial.printf("[WIFI] '%s' TIDAK terlihat -> nyalakan hotspot, pilih pita 2,4 GHz / "
                  "'Maximize Compatibility' (iPhone), cek huruf besar/kecil nama.\n", WIFI_SSID);
  WiFi.scanDelete();
  WiFi.begin(WIFI_SSID, WIFI_PASS); // lanjut mencoba di background
}

void wifiInitTarget() {
  WiFi.onEvent([](WiFiEvent_t e, WiFiEventInfo_t info) {
    s_wifiReason = info.wifi_sta_disconnected.reason;
  }, ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
  WiFi.mode(WIFI_AP_STA);
  if (isHardened(HF_WIFI)) {
    WiFi.softAP(AP_SSID_SECURE, AP_PASS_SECURE); // WPA2-PSK
    Serial.printf("[I9] SoftAP AMAN: SSID '%s' (WPA2)\n", AP_SSID_SECURE);
  } else {
    WiFi.softAP(AP_SSID_DEFAULT); // tanpa password = OPEN
    Serial.printf("[I9] SoftAP RENTAN: SSID '%s' (OPEN)\n", AP_SSID_DEFAULT);
  }
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  Serial.printf("[WIFI] Menghubungkan ke hotspot '%s'", WIFI_SSID);
  for (int i = 0; i < 80 && WiFi.status() != WL_CONNECTED; i++) { delay(250); Serial.print('.'); }
  Serial.println();
  if (WiFi.status() == WL_CONNECTED) {
    Serial.printf("[WIFI] Terhubung. IP target: %s | BSSID SoftAP: %s\n",
                  WiFi.localIP().toString().c_str(), WiFi.softAPmacAddress().c_str());
  } else {
    Serial.println(F("[WIFI] Belum terhubung, akan dicoba ulang di background"));
    wifiDiagnose();
  }
}

// Enkripsi AES-128-CTR -> hex. IV acak dikirim bersama ciphertext.
static void encryptPayload(const String& plain, String& ivHex, String& encHex) {
  uint8_t key[16], iv[16], counter[16], stream[16];
  memcpy(key, MQTT_AES_KEY, 16);
  for (int i = 0; i < 16; i++) iv[i] = (uint8_t)esp_random();
  memcpy(counter, iv, 16);

  size_t len = plain.length();
  uint8_t* out = (uint8_t*)malloc(len);
  if (!out) return;
  size_t off = 0;
  mbedtls_aes_context ctx;
  mbedtls_aes_init(&ctx);
  mbedtls_aes_setkey_enc(&ctx, key, 128);
  mbedtls_aes_crypt_ctr(&ctx, len, &off, counter, stream, (const uint8_t*)plain.c_str(), out);
  mbedtls_aes_free(&ctx);

  char h[3];
  ivHex = ""; encHex = "";
  for (int i = 0; i < 16; i++) { sprintf(h, "%02x", iv[i]); ivHex += h; }
  for (size_t i = 0; i < len; i++) { sprintf(h, "%02x", out[i]); encHex += h; }
  free(out); // hindari memory leak
}

static void publishAnnounce() {
  JsonDocument d;
  d["device_id"] = DEVICE_ID;
  d["ip"] = WiFi.localIP().toString();
  d["ap_bssid"] = WiFi.softAPmacAddress();
  String s; serializeJson(d, s);
  mqtt.publish(TOPIC_ANNOUNCE, s.c_str(), true); // retained
}

static void publishSensor() {
  JsonDocument d;
  d["device"] = "SmartNode";
  d["ldr_raw"] = g_ldrRaw;
  d["light_pct"] = lightPercent();
  d["lamp"] = g_virtualLamp ? "on" : "off";
  String plain; serializeJson(d, plain);

  if (!isHardened(HF_MQTT)) {
    mqtt.publish(TOPIC_SENSOR, plain.c_str()); // I7 plaintext, siapa pun bisa baca
    return;
  }
  String iv, enc;
  encryptPayload(plain, iv, enc);
  JsonDocument e;
  e["iv"] = iv;
  e["enc"] = enc;
  String s; serializeJson(e, s);
  mqtt.publish(TOPIC_SENSOR, s.c_str());
}

static void publishState() {
  JsonDocument d;
  d["mode"] = modeName();
  d["flags"] = g_flags;
  d["switch"] = g_switchHardened ? "AMAN" : "RENTAN";
  d["tamper_lock"] = isTamperLocked();
  d["light_pct"] = lightPercent();
  d["ip"] = WiFi.localIP().toString();
  d["heap"] = ESP.getFreeHeap();
  String s; serializeJson(d, s);
  mqtt.publish(TOPIC_STATE, s.c_str(), true);
}

static bool mqttReconnect() {
  String cid = "iot16-smartnode-" + String((uint32_t)ESP.getEfuseMac(), HEX);
  bool ok = strlen(MQTT_USER) ? mqtt.connect(cid.c_str(), MQTT_USER, MQTT_PASS)
                              : mqtt.connect(cid.c_str());
  if (ok) {
    Serial.println(F("[MQTT] Terhubung ke broker"));
    publishAnnounce();
    publishState();
  } else {
    Serial.printf("[MQTT] Gagal (rc=%d), coba lagi 5 detik\n", mqtt.state());
  }
  return ok;
}

void taskMqttClient(void* pv) {
  mqtt.setServer(MQTT_HOST, MQTT_PORT);
  mqtt.setBufferSize(512);
  // PubSubClient menunggu CONNACK dengan busy-loop tanpa yield. Default 15 s
  // membuat IDLE0 kelaparan lalu task watchdog reset saat broker lambat.
  mqtt.setSocketTimeout(3);
  mqtt.setKeepAlive(30);
  uint32_t lastTry = 0, lastSensor = 0, lastState = 0;

  for (;;) {
    uint32_t now = millis();
    if (WiFi.status() != WL_CONNECTED) {
      // jeda 15 s, reconnect terlalu rapat membuat hotspot HP menolak autentikasi
      if (now - lastTry > 15000) {
        lastTry = now;
        Serial.printf("[WIFI] Putus (kode %u = %s), menyambung ulang...\n", s_wifiReason,
                      wifiReasonText(s_wifiReason));
        WiFi.disconnect();
        WiFi.begin(WIFI_SSID, WIFI_PASS);
      }
    } else if (!mqtt.connected()) {
      if (now - lastTry > 5000) { lastTry = now; mqttReconnect(); }
    } else {
      mqtt.loop();
      if (now - lastSensor >= SENSOR_PUBLISH_MS) { lastSensor = now; publishSensor(); }
      if (now - lastState >= STATE_PUBLISH_MS)   { lastState = now; publishState(); }
      if (g_tamperEventPending) {
        g_tamperEventPending = false;
        char alert[96];
        snprintf(alert, sizeof(alert),
                 "{\"event\":\"TAMPER\",\"detail\":\"Getaran terdeteksi, layanan dikunci %u detik\"}",
                 (unsigned)(TAMPER_LOCK_MS / 1000));
        mqtt.publish(TOPIC_ALERT, alert);
        publishState();
      }
    }
    static uint32_t lastBle = 0;
    if (now - lastBle >= 1000) { lastBle = now; bleServerUpdate(); }
    vTaskDelay(pdMS_TO_TICKS(50));
  }
}
