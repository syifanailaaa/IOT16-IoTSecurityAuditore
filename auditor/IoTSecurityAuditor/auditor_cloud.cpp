// auditor_cloud.cpp Komunikasi MQTT dua arah dengan Node-RED (Modul 9)
// Pub TOPIC_REPORT -> laporan audit JSON (skor + matriks OWASP)
// Pub TOPIC_STATUS -> status ringkas (fase, mode, mute)
// Sub TOPIC_COMMAND -> START_FULL_AUDIT / START_BLE_ONLY / MUTE_BUZZER / RESET_STATUS
// Sub TOPIC_TGT_ANNOUNCE -> perbarui whitelist IP target otomatis
#include <WiFi.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include "auditor_cloud.h"
#include "auditor_config.h"
#include "auditor_io.h"
#include "auditor_score.h"
#include "auditor_whitelist.h"
#include "auditor_discovery.h"

static WiFiClient net;
static PubSubClient mqtt(net);

bool cloudConnected() { return mqtt.connected(); }

// Terapkan perintah. `ip` dipakai untuk perintah whitelist (ADD/REMOVE/SET);
// untuk perintah lain boleh kosong.
static void applyCommand(const String& cmd, const String& ip) {
  Serial.printf("[CMD] Terima perintah: %s %s\n", cmd.c_str(), ip.c_str());
  kickIdleTimer();
  if (cmd == "START_FULL_AUDIT") { g_mode = MODE_FULL;     g_scanRequested = true; }
  else if (cmd == "START_BLE_ONLY") { g_mode = MODE_BLE_ONLY; g_scanRequested = true; }
  else if (cmd == "MUTE_BUZZER") { g_muted = true; }
  else if (cmd == "UNMUTE_BUZZER") { g_muted = false; }
  else if (cmd == "RESET_STATUS") { g_phase = PH_IDLE; }
  else if (cmd == "DISCOVER") { g_discoverRequested = true; } // pemindaian pasif
  // manajemen whitelist (consent) operator memilih target dari Discovery
  else if (cmd == "ADD_TARGET")    { if (ip.length()) wlAdd(ip.c_str()); }
  else if (cmd == "REMOVE_TARGET") { if (ip.length()) wlRemove(ip.c_str()); }
  else if (cmd == "CLEAR_TARGETS") { wlClear(); }
  else if (cmd == "SET_TARGET") {
    // jadikan IP ini target aktif berikutnya (harus sudah diizinkan)
    if (ip.length() && wlAllows(ip.c_str())) {
      strncpy(g_targetIp, ip.c_str(), sizeof(g_targetIp) - 1);
      g_targetIp[sizeof(g_targetIp) - 1] = '\0';
      Serial.printf("[CMD] Target aktif -> %s\n", g_targetIp);
    } else {
      Serial.printf("[CMD] SET_TARGET ditolak: %s belum di-whitelist\n", ip.c_str());
    }
  }
}

static void onMessage(char* topic, byte* payload, unsigned int len) {
  String msg; msg.reserve(len);
  for (unsigned int i = 0; i < len; i++) msg += (char)payload[i];
  msg.trim();

  if (strcmp(topic, TOPIC_COMMAND) == 0) {
    // Terima perintah polos ("START_FULL_AUDIT") atau JSON {"cmd" "..","ip" ".."}
    if (msg.startsWith("{")) {
      JsonDocument d;
      if (deserializeJson(d, msg) == DeserializationError::Ok && d["cmd"].is<const char*>()) {
        String ip = d["ip"].is<const char*>() ? String((const char*)d["ip"]) : String("");
        applyCommand(String((const char*)d["cmd"]), ip);
      }
    } else {
      msg.toUpperCase();
      applyCommand(msg, "");
    }
  } else if (strcmp(topic, TOPIC_TGT_ANNOUNCE) == 0) {
    JsonDocument d;
    if (deserializeJson(d, msg) == DeserializationError::Ok && d["ip"].is<const char*>()) {
      const char* ip = d["ip"];
      if (ip && strlen(ip) < sizeof(g_targetIp)) {
        strncpy(g_targetIp, ip, sizeof(g_targetIp) - 1);
        strncpy(g_report.targetIp, ip, sizeof(g_report.targetIp) - 1);
        wlAdd(ip); // SmartNode mendaftarkan diri -> testbed sendiri
        Serial.printf("[WL] Target SmartNode diumumkan & diizinkan -> %s\n", g_targetIp);
      }
    }
  }
}

void cloudPublishReport() {
  if (!mqtt.connected()) return;
  AuditReport_t r; reportSnapshot(r);

  JsonDocument doc;
  doc["device_id"] = DEVICE_ID;
  doc["target_ip"] = r.targetIp;
  doc["target_ssid"] = r.targetSsid;
  doc["scan_duration_ms"] = r.durationMs;
  doc["security_score"] = r.score;
  doc["risk_level"] = r.risk;

  JsonObject f = doc["findings"].to<JsonObject>();
  struct Item { OwaspCode_t code; const char* key; };
  const Item items[OWASP_SLOTS] = {
    { OWASP_I1_WEAK_PASS,     "I1_weak_password" },
    { OWASP_I2_INSECURE_PORT, "I2_insecure_services" },
    { OWASP_I3_INSECURE_API,  "I3_insecure_api" },
    { OWASP_I6_PRIVACY_ISSUE, "I6_privacy_issue" },
    { OWASP_I7_INSECURE_XFER, "I7_insecure_transfer" },
    { OWASP_I9_INSECURE_DEF,  "I9_insecure_default" },
  };
  for (auto& it : items) {
    const CategoryResult_t& c = r.cat[it.code];
    JsonObject o = f[it.key].to<JsonObject>();
    o["status"] = !c.tested ? "SKIP" : (c.pass ? "PASS" : "FAIL");
    o["penalty"] = c.penalty;
    o["detail"] = c.detail;
  }
  String out; serializeJson(doc, out);
  g_reportSent = mqtt.publish(TOPIC_REPORT, out.c_str(), true);
  Serial.printf("[MQTT] Laporan audit %s (%u byte)\n", g_reportSent ? "terkirim" : "GAGAL dikirim",
                (unsigned)out.length());
}

static void publishStatus() {
  if (!mqtt.connected()) return;
  JsonDocument d;
  d["phase"] = phaseName(g_phase);
  d["mode"] = (g_mode == MODE_FULL) ? "FULL" : "BLE_ONLY";
  d["muted"] = g_muted;
  d["target_ip"] = g_targetIp;
  d["wl_count"] = wlCount();
  String s; serializeJson(d, s);
  mqtt.publish(TOPIC_STATUS, s.c_str());
}

// Publish daftar IP yang diizinkan (retained) agar dashboard tahu status consent
static void publishWhitelist() {
  if (!mqtt.connected()) return;
  String arr; wlToJsonArray(arr);
  mqtt.publish(TOPIC_WHITELIST, arr.c_str(), true);
}

// Publish hasil Discovery (pasif). Setiap perangkat diberi penanda apakah
// sudah diizinkan (allowed) sehingga dashboard bisa menyorot tombol izinkan.
static void publishDiscovery() {
  if (!mqtt.connected()) return;
  JsonDocument doc;
  doc["count"] = discCount();
  JsonArray a = doc["devices"].to<JsonArray>();
  static const char* srcName[] = { "WIFI", "BLE", "MDNS" };
  for (uint8_t i = 0; i < discCount(); i++) {
    const DiscDevice_t* d = discGet(i);
    if (!d) continue;
    JsonObject o = a.add<JsonObject>();
    o["src"]  = srcName[d->source <= 2 ? d->source : 0];
    o["name"] = d->name;
    o["ip"]   = d->ip;
    o["rssi"] = d->rssi;
    o["flag"] = d->openOrDefault; // OPEN / nama bawaan pabrik
    o["known"] = d->isKnownTarget; // testbed kelompok sendiri
    o["allowed"] = (d->ip[0] && wlAllows(d->ip)); // sudah di-whitelist?
  }
  String out; serializeJson(doc, out);
  mqtt.publish(TOPIC_DISCOVERY, out.c_str());
  Serial.printf("[MQTT] Discovery dipublish (%u perangkat)\n", discCount());
}

static bool reconnect() {
  String cid = "iot16-auditor-pub-" + String((uint32_t)ESP.getEfuseMac(), HEX);
  bool ok = strlen(MQTT_USER) ? mqtt.connect(cid.c_str(), MQTT_USER, MQTT_PASS)
                              : mqtt.connect(cid.c_str());
  if (ok) {
    mqtt.subscribe(TOPIC_COMMAND);
    mqtt.subscribe(TOPIC_TGT_ANNOUNCE);
    Serial.println(F("[MQTT] Terhubung ke broker, subscribe command + announce"));
    publishStatus();
    publishWhitelist();
  }
  return ok;
}

void taskCloudPublisher(void* pv) {
  mqtt.setServer(MQTT_HOST, MQTT_PORT);
  mqtt.setBufferSize(1024);
  mqtt.setSocketTimeout(MQTT_SOCKET_TIMEOUT_S); // cegah task watchdog saat broker lambat
  mqtt.setKeepAlive(30);
  mqtt.setCallback(onMessage);
  uint32_t lastTry = 0, lastStatus = 0;
  Phase_t lastPhase = PH_IDLE;
  uint8_t lastWlCount = 255;
  uint8_t pendingTries = 0;
  uint32_t lastReportTry = 0;

  uint32_t lastWifiTry = millis();
  for (;;) {
    if (WiFi.status() != WL_CONNECTED) {
      // misalnya setelah light sleep, sambung ulang dengan jeda agar hotspot tidak menolak
      if (millis() - lastWifiTry > 15000) {
        lastWifiTry = millis();
        Serial.println(F("[WIFI] Putus, menyambung ulang ke hotspot..."));
        WiFi.disconnect();
        WiFi.begin(WIFI_SSID, WIFI_PASS);
      }
    } else {
      if (!mqtt.connected()) {
        if (millis() - lastTry > 4000) { lastTry = millis(); reconnect(); }
      } else {
        mqtt.loop();
        // kirim laporan tepat ketika audit selesai
        Phase_t p = g_phase;
        if ((p == PH_DONE || p == PH_TIMEOUT) && lastPhase != p) { pendingTries = 3; lastReportTry = 0; }
        lastPhase = p;
        // laporan yang gagal terkirim dicoba ulang (maks 3x, jeda 2 detik)
        if (pendingTries && millis() - lastReportTry > 2000) {
          lastReportTry = millis();
          cloudPublishReport();
          pendingTries = g_reportSent ? 0 : pendingTries - 1;
        }
        // hasil Discovery siap -> publish daftar perangkat
        if (g_discoveryReady) { g_discoveryReady = false; publishDiscovery(); }
        // whitelist berubah -> publish daftar izin terbaru
        if (wlCount() != lastWlCount) { lastWlCount = wlCount(); publishWhitelist(); }
        if (millis() - lastStatus > 3000) { lastStatus = millis(); publishStatus(); }
      }
    }
    vTaskDelay(pdMS_TO_TICKS(50));
  }
}
