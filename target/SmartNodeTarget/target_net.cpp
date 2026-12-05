// target_net.cpp HTTP API (port 80), Telnet (23), Debug port (8080)
// Server HTTP mini dibuat di atas WiFiServer/WiFiClient (Modul 7),
// sehingga perilaku Mode Rentan vs Mode Aman bisa diatur penuh.
#include <WiFi.h>
#include <ArduinoJson.h>
#include "target_net.h"
#include "target_state.h"
#include "target_config.h"

// Utilitas kecil

// Baca 1 baris (sampai \n) dengan batas waktu, tanpa memblokir selamanya
static bool readLine(WiFiClient& c, String& out, uint32_t timeoutMs, size_t maxLen = 512) {
  out = "";
  uint32_t t0 = millis();
  while (millis() - t0 < timeoutMs) {
    while (c.available()) {
      char ch = (char)c.read();
      if (ch == '\n') { out.trim(); return true; }
      if (out.length() < maxLen) out += ch;
    }
    if (!c.connected()) break;
    vTaskDelay(pdMS_TO_TICKS(2));
  }
  out.trim();
  return out.length() > 0;
}

// Decoder Base64 sederhana (untuk header "Authorization Basic ...")
static String b64decode(const String& in) {
  static const char* tbl = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  String out;
  uint32_t buf = 0; int bits = 0;
  for (size_t i = 0; i < in.length(); i++) {
    const char* p = strchr(tbl, in[i]);
    if (!p || in[i] == 0) continue; // lewati '=' dan karakter lain
    buf = (buf << 6) | (uint32_t)(p - tbl);
    bits += 6;
    if (bits >= 8) { bits -= 8; out += (char)((buf >> bits) & 0xFF); }
  }
  return out;
}

static bool checkCredential(const String& user, const String& pass) {
  if (isHardened(HF_AUTH)) return user == STRONG_USER && pass == STRONG_PASS;
  // Mode Rentan kredensial bawaan diterima (I1)
  return (user == DEFAULT_USER && pass == DEFAULT_PASS) ||
         (user == STRONG_USER && pass == STRONG_PASS);
}

// Lockout login (Mode Aman)
static uint8_t  loginFailCount = 0;
static uint32_t loginLockUntil = 0;

// Rate limiter per IP (Mode Aman, I3)
struct RateSlot { uint32_t ip; uint32_t windowStart; uint16_t count; };
static RateSlot rateTable[4];

static bool rateLimited(IPAddress ip) {
  uint32_t key = (uint32_t)ip;
  uint32_t now = millis();
  RateSlot* slot = nullptr;
  for (auto& s : rateTable) if (s.ip == key) slot = &s;
  if (!slot) { // ganti slot paling lama
    slot = &rateTable[0];
    for (auto& s : rateTable) if (s.windowStart < slot->windowStart) slot = &s;
    slot->ip = key; slot->windowStart = now; slot->count = 0;
  }
  if (now - slot->windowStart > RATE_LIMIT_WINDOW_MS) { slot->windowStart = now; slot->count = 0; }
  slot->count++;
  return slot->count > RATE_LIMIT_MAX;
}

// HTTP request/response
struct HttpReq {
  String method, path, authBasic, token, body;
  IPAddress ip;
};

static void sendResp(WiFiClient& c, int code, const char* status, const String& body,
                     const char* extraHeader = nullptr) {
  c.printf("HTTP/1.1 %d %s\r\n", code, status);
  c.print("Content-Type: application/json\r\n");
  if (extraHeader) c.print(extraHeader);
  c.printf("Content-Length: %u\r\nConnection: close\r\n\r\n", (unsigned)body.length());
  c.print(body);
}

static bool parseRequest(WiFiClient& c, HttpReq& r) {
  String line;
  if (!readLine(c, line, 1500)) return false;
  int s1 = line.indexOf(' '), s2 = line.indexOf(' ', s1 + 1);
  if (s1 < 0 || s2 < 0) return false;
  r.method = line.substring(0, s1);
  r.path = line.substring(s1 + 1, s2);
  int q = r.path.indexOf('?');
  if (q >= 0) r.path = r.path.substring(0, q);

  int contentLen = 0;
  while (readLine(c, line, 1000)) { // baca header sampai baris kosong
    if (line.length() == 0) break;
    String low = line; low.toLowerCase();
    if (low.startsWith("authorization: basic ")) r.authBasic = b64decode(line.substring(21));
    else if (low.startsWith("authorization: bearer ")) r.token = line.substring(22);
    else if (low.startsWith("x-auth-token: ")) r.token = line.substring(14);
    else if (low.startsWith("content-length: ")) contentLen = line.substring(16).toInt();
  }
  contentLen = constrain(contentLen, 0, 256);
  uint32_t t0 = millis();
  while ((int)r.body.length() < contentLen && millis() - t0 < 1000) {
    if (c.available()) r.body += (char)c.read(); else vTaskDelay(pdMS_TO_TICKS(2));
  }
  r.token.trim();
  r.ip = c.remoteIP();
  return true;
}

static bool tokenValid(const HttpReq& r) { return r.token.length() > 0 && r.token == g_apiToken; }

// Endpoint data Mode Rentan bebas diakses; Mode Aman wajib token (I3)
static bool requireToken(WiFiClient& c, const HttpReq& r) {
  if (!isHardened(HF_API) || tokenValid(r)) return true;
  sendResp(c, 401, "Unauthorized", "{\"error\":\"token required\"}");
  return false;
}

static void handleRequest(WiFiClient& c, HttpReq& r) {
  Serial.printf("[HTTP] %s %s dari %s\n", r.method.c_str(), r.path.c_str(), r.ip.toString().c_str());

  if (isTamperLocked()) { sendResp(c, 423, "Locked", "{\"error\":\"tamper lock\"}"); return; }
  if (isHardened(HF_API) && rateLimited(r.ip)) {
    sendResp(c, 429, "Too Many Requests", "{\"error\":\"rate limit\"}");
    return;
  }

  JsonDocument doc;
  String out;

  if (r.path == "/" ) {
    doc["device"] = "SmartNode Room Monitor";
    doc["endpoints"] = "/status /sensor /config /control /login";
  }
  else if (r.path == "/status") {
    doc["device"] = "SmartNode";
    doc["fw"] = "1.0.0";
    doc["status"] = "online";
    if (!isHardened(HF_PRIV)) { // I6 data pribadi bocor tanpa proteksi
      doc["owner"] = FAKE_OWNER;
      doc["email"] = FAKE_EMAIL;
      doc["phone"] = FAKE_PHONE;
      doc["location"] = FAKE_LOCATION;
      doc["mac"] = WiFi.macAddress();
    }
  }
  else if (r.path == "/sensor") {
    if (!requireToken(c, r)) return;
    doc["ldr_raw"] = g_ldrRaw;
    doc["light_pct"] = lightPercent();
    doc["lamp"] = g_virtualLamp ? "on" : "off";
  }
  else if (r.path == "/config") {
    if (!requireToken(c, r)) return;
    doc["wifi_ssid"] = WIFI_SSID;
    if (isHardened(HF_API)) {
      doc["wifi_pass"] = "********"; // walau ber-token, rahasia tetap disamarkan
    } else {
      doc["wifi_pass"] = WIFI_PASS; // I3 konfigurasi sensitif bocor
      doc["admin_user"] = DEFAULT_USER;
      doc["admin_pass"] = DEFAULT_PASS;
    }
    doc["mqtt_topic"] = TOPIC_SENSOR;
  }
  else if (r.path == "/control") {
    if (r.method != "POST") { sendResp(c, 405, "Method Not Allowed", "{\"error\":\"use POST\"}"); return; }
    if (!requireToken(c, r)) return;
    JsonDocument in;
    if (deserializeJson(in, r.body) == DeserializationError::Ok && in["lamp"].is<const char*>()) {
      g_virtualLamp = String((const char*)in["lamp"]) == "on";
    } else {
      g_virtualLamp = !g_virtualLamp;
    }
    doc["result"] = "ok";
    doc["lamp"] = g_virtualLamp ? "on" : "off";
  }
  else if (r.path == "/login") {
    if (isHardened(HF_AUTH) && (int32_t)(loginLockUntil - millis()) > 0) {
      sendResp(c, 429, "Too Many Requests", "{\"error\":\"account locked\"}");
      return;
    }
    int sep = r.authBasic.indexOf(':');
    String user = sep >= 0 ? r.authBasic.substring(0, sep) : "";
    String pass = sep >= 0 ? r.authBasic.substring(sep + 1) : "";
    if (sep >= 0 && checkCredential(user, pass)) {
      loginFailCount = 0;
      doc["login"] = "ok";
      doc["token"] = g_apiToken;
    } else {
      if (isHardened(HF_AUTH) && ++loginFailCount >= MAX_LOGIN_FAIL) {
        loginLockUntil = millis() + LOCKOUT_MS;
        loginFailCount = 0;
        Serial.println(F("[HTTP] Terlalu banyak login gagal -> lockout 60 detik"));
      }
      sendResp(c, 401, "Unauthorized", "{\"error\":\"invalid credential\"}",
               "WWW-Authenticate: Basic realm=\"SmartNode\"\r\n");
      return;
    }
  }
  else {
    sendResp(c, 404, "Not Found", "{\"error\":\"not found\"}");
    return;
  }

  serializeJson(doc, out);
  sendResp(c, 200, "OK", out);
}

void taskHttpServer(void* pv) {
  WiFiServer server(80);
  server.begin();
  Serial.println(F("[HTTP] Server API aktif di port 80"));
  for (;;) {
    WiFiClient client = server.available();
    if (client) {
      HttpReq req;
      if (parseRequest(client, req)) handleRequest(client, req);
      client.flush();
      vTaskDelay(pdMS_TO_TICKS(5));
      client.stop();
    }
    vTaskDelay(pdMS_TO_TICKS(10));
  }
}

// Telnet (port 23) & Debug port (8080) hanya aktif jika HF_PORT = 0

// Baca input telnet, buang byte negosiasi IAC (0xFF xx xx)
static bool telnetReadLine(WiFiClient& c, String& out, uint32_t timeoutMs) {
  out = "";
  uint32_t t0 = millis();
  while (millis() - t0 < timeoutMs && c.connected()) {
    while (c.available()) {
      int ch = c.read();
      if (ch == 0xFF) { c.read(); c.read(); continue; }
      if (ch == '\n') { out.trim(); return true; }
      if (ch >= 32 && ch < 127 && out.length() < 64) out += (char)ch;
    }
    vTaskDelay(pdMS_TO_TICKS(5));
  }
  return false;
}

static void telnetSession(WiFiClient& c) {
  Serial.printf("[TELNET] Koneksi dari %s\n", c.remoteIP().toString().c_str());
  c.print("\r\nSmartNode BusyBox v1.0 (debug build)\r\n");
  bool ok = false;
  for (int attempt = 0; attempt < 3 && !ok && c.connected(); attempt++) {
    String user, pass;
    c.print("login: ");
    if (!telnetReadLine(c, user, 15000)) break;
    c.print("Password: ");
    if (!telnetReadLine(c, pass, 15000)) break;
    ok = checkCredential(user, pass);
    if (!ok) { c.print("\r\nLogin incorrect\r\n"); vTaskDelay(pdMS_TO_TICKS(500)); }
  }
  if (!ok) { c.stop(); return; }

  c.print("\r\nWelcome to SmartNode shell. Type 'help'.\r\n");
  String cmd;
  while (c.connected()) {
    c.print("admin@smartnode:~$ ");
    if (!telnetReadLine(c, cmd, 60000)) break;
    if (cmd == "exit") break;
    else if (cmd == "help") c.print("help | status | sensor | exit\r\n");
    else if (cmd == "status") c.printf("mode=%s heap=%u\r\n", modeName(), (unsigned)ESP.getFreeHeap());
    else if (cmd == "sensor") c.printf("ldr=%u light=%u%%\r\n", g_ldrRaw, lightPercent());
    else if (cmd.length()) c.printf("sh: %s: not found\r\n", cmd.c_str());
  }
  c.stop();
}

void taskTelnetServer(void* pv) {
  if (isHardened(HF_PORT)) {
    Serial.println(F("[I2] Port 23 (Telnet) & 8080 (Debug) DITUTUP"));
    vTaskDelete(NULL); // Mode Aman task tidak diperlukan
    return;
  }
  WiFiServer telnet(23), debug(8080);
  telnet.begin();
  debug.begin();
  Serial.println(F("[I2] Port 23 (Telnet) & 8080 (Debug) TERBUKA"));
  for (;;) {
    WiFiClient d = debug.available();
    if (d) { // debug port membocorkan info internal
      d.printf("SMARTNODE DEBUG CONSOLE\r\nmode=%s flags=0x%02X heap=%u token=%s\r\n",
               modeName(), (unsigned)g_flags, (unsigned)ESP.getFreeHeap(), g_apiToken);
      vTaskDelay(pdMS_TO_TICKS(20));
      d.stop();
    }
    WiFiClient t = telnet.available();
    if (t) telnetSession(t);
    vTaskDelay(pdMS_TO_TICKS(20));
  }
}
