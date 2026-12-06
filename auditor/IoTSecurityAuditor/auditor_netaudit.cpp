// auditor_netaudit.cpp Mesin audit jaringan defensif (ESP32 #1)
// Lingkup hanya memeriksa perangkat testbed kelompok (ESP32 #2) yang
// lolos whitelist. Setiap fase
// I9 -> cek tipe enkripsi AP & pola SSID default (WiFi.scanNetworks)
// I2 -> TCP connect singkat ke daftar port, lalu tutup (bukan serangan)
// I1 -> coba beberapa kredensial bawaan pabrik ke endpoint /login target
// I3 -> cek endpoint API target dapat diakses tanpa token
// I7 -> subscribe topik sensor target, cek apakah data terbaca plaintext
// Hasil tiap fase dikirim sebagai AuditFinding_t ke koordinator.
#include <WiFi.h>
#include <WiFiClient.h>
#include <HTTPClient.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include "mbedtls/base64.h"
#include "auditor_netaudit.h"
#include "auditor_config.h"
#include "auditor_whitelist.h"

// util kirim 1 temuan ke queue
static void pushFinding(OwaspCode_t code, Severity_t sev, uint8_t penalty, const char* detail) {
  AuditFinding_t f;
  f.code = code;
  f.severity = (uint8_t)sev;
  f.penalty = (sev == SEV_PASS) ? 0 : penalty;
  strncpy(f.detail, detail, sizeof(f.detail) - 1);
  f.detail[sizeof(f.detail) - 1] = '\0';
  xQueueSend(xFindingQueue, &f, pdMS_TO_TICKS(200));
  Serial.printf("   [%s] %s | %s\n", owaspName(code),
                sev == SEV_PASS ? "PASS" : "FAIL", detail);
}

// Pagar utama etika alat audit aktif hanya untuk IP yang sudah diizinkan
// operator (consent) lewat daftar whitelist. Operator mengisinya dari hasil
// Discovery di Node-RED, jadi setiap target di sini sudah disetujui.
bool whitelistAllowsIp(const char* ip) {
  if (!ip || ip[0] == '\0' || strcmp(ip, "0.0.0.0") == 0) return false;
  return wlAllows(ip);
}

// I9 Insecure Default Settings (Wi-Fi Open / SSID bawaan)
void auditWifiDefaults() {
  int n = WiFi.scanNetworks(false, false, false, 200);
  bool found = false, pass = true;
  char detail[64] = "SSID target tidak terlihat";

  for (int i = 0; i < n; i++) {
    String ssid = WiFi.SSID(i);
    bool isTargetVuln   = ssid == TARGET_SSID_VULN;
    bool isTargetSecure = ssid == TARGET_SSID_SECURE;
    if (!isTargetVuln && !isTargetSecure) continue; // abaikan jaringan milik orang lain

    found = true;
    wifi_auth_mode_t enc = WiFi.encryptionType(i);
    bool open = (enc == WIFI_AUTH_OPEN);
    bool defaultName = isTargetVuln; // SSID "SmartNode_Default" = pola bawaan

    strncpy(g_report.targetSsid, ssid.c_str(), sizeof(g_report.targetSsid) - 1);
    if (open || defaultName) {
      pass = false;
      snprintf(detail, sizeof(detail), "AP '%s' %s%s", ssid.c_str(),
               open ? "OPEN" : "WPA2", defaultName ? " + SSID default" : "");
    } else {
      snprintf(detail, sizeof(detail), "AP '%s' WPA2, SSID non-default", ssid.c_str());
    }
    break;
  }
  WiFi.scanDelete();
  if (!found) { pushFinding(OWASP_I9_INSECURE_DEF, SEV_PASS, 0, detail); return; }
  pushFinding(OWASP_I9_INSECURE_DEF, pass ? SEV_PASS : SEV_HIGH, PENALTY_I9, detail);
}

// I2 Insecure Network Services (TCP connect probe)
// Membuka koneksi TCP singkat lalu langsung menutupnya, hanya untuk
// mengetahui port mana yang terbuka. Tidak mengirim payload apa pun.
void auditOpenPorts() {
  if (!whitelistAllowsIp(g_targetIp)) {
    pushFinding(OWASP_I2_INSECURE_PORT, SEV_PASS, 0, "Target di luar whitelist, dilewati");
    return;
  }
  char openList[48] = "";
  int openCount = 0, riskyCount = 0;

  for (size_t i = 0; i < AUDIT_PORTS_COUNT; i++) {
    uint16_t port = AUDIT_PORTS[i];
    WiFiClient c;
    bool open = c.connect(g_targetIp, port, CONNECT_TIMEOUT_MS);
    if (!open) { // satu kali coba ulang, paket SYN bisa hilang di hotspot HP
      vTaskDelay(pdMS_TO_TICKS(100));
      open = c.connect(g_targetIp, port, CONNECT_TIMEOUT_MS);
    }
    if (open) {
      openCount++;
      if (port == 23 || port == 8080) riskyCount++; // Telnet / debug = tidak perlu & tidak aman
      char tmp[8];
      snprintf(tmp, sizeof(tmp), "%s%u", openList[0] ? "," : "", port);
      strncat(openList, tmp, sizeof(openList) - strlen(openList) - 1);
      c.stop();
    }
    vTaskDelay(pdMS_TO_TICKS(30));
  }

  char detail[64];
  if (openCount == 0) {
    pushFinding(OWASP_I2_INSECURE_PORT, SEV_PASS, 0, "Tidak ada port terbuka");
    return;
  }
  snprintf(detail, sizeof(detail), "Port terbuka: %s", openList);
  // Hanya port 80/1883 (HTTP+MQTT) = wajar untuk layanan ini -> PASS.
  // Jika ada Telnet(23)/debug(8080) -> layanan tidak aman -> FAIL.
  pushFinding(OWASP_I2_INSECURE_PORT, riskyCount ? SEV_HIGH : SEV_PASS, PENALTY_I2, detail);
}

// util HTTP GET dengan timeout
static int httpGet(const char* path, String& body, const char* authHeader = nullptr,
                   const char* authValue = nullptr) {
  HTTPClient http;
  char url[96];
  snprintf(url, sizeof(url), "http://%s%s", g_targetIp, path);
  WiFiClient c;
  if (!http.begin(c, url)) return -1;
  http.setTimeout(HTTP_TIMEOUT_MS);
  if (authHeader) http.addHeader(authHeader, authValue);
  int code = http.GET();
  if (code > 0) body = http.getString();
  http.end();
  return code;
}

// Susun nilai header Basic Auth dari "user pass" -> "Basic <base64>"
static void basicAuth(const char* user, const char* pass, char* out, size_t outLen) {
  char pair[48];
  snprintf(pair, sizeof(pair), "%s:%s", user, pass);
  unsigned char b64[72]; size_t olen = 0;
  mbedtls_base64_encode(b64, sizeof(b64), &olen, (const unsigned char*)pair, strlen(pair));
  snprintf(out, outLen, "Basic %.*s", (int)olen, b64);
}

// Apakah body HTTP memuat kata kunci data sensitif (dipakai cek I3 generik)
static bool bodyLeaksSecret(const String& b) {
  return b.indexOf("pass") >= 0 || b.indexOf("admin") >= 0 || b.indexOf("ssid") >= 0 ||
         b.indexOf("token") >= 0 || b.indexOf("secret") >= 0 || b.indexOf("apikey") >= 0 ||
         b.indexOf("api_key") >= 0;
}

// I1 Weak/Default Password + I3 Insecure API
// I1 uji apakah endpoint /login target menerima kredensial bawaan pabrik.
// I3 uji apakah /config (data sensitif) bisa dibaca tanpa token.
void auditHttpAuthAndApi() {
  if (!whitelistAllowsIp(g_targetIp)) {
    pushFinding(OWASP_I1_WEAK_PASS, SEV_PASS, 0, "Target di luar whitelist, dilewati");
    pushFinding(OWASP_I3_INSECURE_API, SEV_PASS, 0, "Target di luar whitelist, dilewati");
    return;
  }

  // Cek dulu apakah target melayani HTTP sama sekali
  String rootBody;
  int rootCode = httpGet("/", rootBody);
  if (rootCode <= 0) {
    pushFinding(OWASP_I1_WEAK_PASS,  SEV_PASS, 0, "Tidak ada layanan HTTP di target");
    pushFinding(OWASP_I3_INSECURE_API, SEV_PASS, 0, "Tidak ada layanan HTTP di target");
    return;
  }

  // I1 kredensial bawaan pabrik
  // Diuji ke dua endpoint /login (pola SmartNode) & "/" (perangkat umum
  // yang memakai HTTP Basic Auth). Dinilai FAIL bila
  // - SmartNode body "/login" berisi {"login" "ok"}, atau
  // - umum root minta auth (tanpa kredensial 401), lalu kredensial
  // bawaan membuatnya jadi 200 -> login lemah diterima.
  bool rootNeedsAuth = (rootCode == 401);
  bool weakAccepted = false;
  char credDetail[64];
  snprintf(credDetail, sizeof(credDetail),
           rootNeedsAuth ? "Login bawaan ditolak (butuh auth)" : "Tak ada login untuk diuji");

  for (size_t i = 0; i < AUDIT_CREDS_COUNT && !weakAccepted; i++) {
    char hv[80];
    basicAuth(AUDIT_CREDS[i].user, AUDIT_CREDS[i].pass, hv, sizeof(hv));

    String b1; int c1 = httpGet("/login", b1, "Authorization", hv);
    if (c1 == 200 && b1.indexOf("\"login\":\"ok\"") >= 0) {
      weakAccepted = true;
    } else if (rootNeedsAuth) {
      String b2; int c2 = httpGet("/", b2, "Authorization", hv);
      if (c2 == 200) weakAccepted = true;
    }
    if (weakAccepted)
      snprintf(credDetail, sizeof(credDetail), "Login bawaan %s:%s diterima",
               AUDIT_CREDS[i].user, AUDIT_CREDS[i].pass);
    vTaskDelay(pdMS_TO_TICKS(40));
  }
  pushFinding(OWASP_I1_WEAK_PASS, weakAccepted ? SEV_CRITICAL : SEV_PASS, PENALTY_I1, credDetail);

  // I3 endpoint/halaman sensitif tanpa token
  // SmartNode mengekspos /config; perangkat umum sering membocorkan data di
  // root atau endpoint umum. Diperiksa TANPA header auth.
  static const char* apiPaths[] = { "/config", "/status", "/api", "/info" };
  bool leaked = false; int leakCode = 0; char leakPath[12] = "/";
  // root sudah diambil di atas (tanpa auth)
  if (rootCode == 200 && bodyLeaksSecret(rootBody)) { leaked = true; leakCode = rootCode; }
  for (size_t i = 0; i < 4 && !leaked; i++) {
    String b; int c = httpGet(apiPaths[i], b);
    if (c == 200 && bodyLeaksSecret(b)) {
      leaked = true; leakCode = c;
      strncpy(leakPath, apiPaths[i], sizeof(leakPath) - 1); leakPath[sizeof(leakPath) - 1] = '\0';
    }
    vTaskDelay(pdMS_TO_TICKS(30));
  }
  char apiDetail[64];
  if (leaked) snprintf(apiDetail, sizeof(apiDetail), "GET %s %d bocorkan data sensitif", leakPath, leakCode);
  else        snprintf(apiDetail, sizeof(apiDetail), "API butuh token / tak bocor data");
  pushFinding(OWASP_I3_INSECURE_API, leaked ? SEV_CRITICAL : SEV_PASS, PENALTY_I3, apiDetail);
}

// I7 (bagian MQTT) Insecure Data Transfer
// Subscribe topik sensor target di broker, cek apakah payload berisi data
// terbaca (plaintext) atau sudah terenkripsi.
static volatile bool mqttGotMsg = false;
static bool mqttPlaintext = false;

static void onMqttMsg(char* topic, byte* payload, unsigned int len) {
  mqttGotMsg = true;
  String s; s.reserve(len);
  for (unsigned int i = 0; i < len && i < 200; i++) s += (char)payload[i];
  // Payload aman berbentuk {"iv" ..,"enc" ..}; plaintext memuat "ldr_raw"/"light_pct"
  mqttPlaintext = (s.indexOf("ldr_raw") >= 0 || s.indexOf("light_pct") >= 0);
}

void auditMqttPlaintext() {
  WiFiClient net;
  PubSubClient mqc(net);
  mqc.setServer(MQTT_HOST, MQTT_PORT);
  mqc.setCallback(onMqttMsg);
  mqc.setBufferSize(512);
  mqc.setSocketTimeout(MQTT_SOCKET_TIMEOUT_S);

  mqttGotMsg = false; mqttPlaintext = false;
  String cid = "iot16-auditor-" + String((uint32_t)ESP.getEfuseMac(), HEX);
  bool conn = strlen(MQTT_USER) ? mqc.connect(cid.c_str(), MQTT_USER, MQTT_PASS)
                                : mqc.connect(cid.c_str());
  if (!conn) {
    // Broker tak terjangkau bukan bukti aman, jadi tidak dinilai PASS.
    // I7 tetap dinilai dari uji GATT pada fase BLE.
    Serial.println(F("   [I7] SKIP | Broker MQTT tak terjangkau, uji MQTT dilewati"));
    return;
  }
  mqc.subscribe(TOPIC_TGT_SENSOR);
  uint32_t t0 = millis();
  while (millis() - t0 < MQTT_SNIFF_MS && !mqttGotMsg) { mqc.loop(); vTaskDelay(pdMS_TO_TICKS(20)); }
  mqc.disconnect();

  if (!mqttGotMsg)
    Serial.println(F("   [I7] SKIP | MQTT: tak ada data sensor terbaca, uji MQTT dilewati"));
  else if (mqttPlaintext)
    pushFinding(OWASP_I7_INSECURE_XFER, SEV_CRITICAL, PENALTY_I7, "MQTT sensor plaintext terbaca");
  else
    pushFinding(OWASP_I7_INSECURE_XFER, SEV_PASS, 0, "MQTT sensor terenkripsi (aman)");
}
