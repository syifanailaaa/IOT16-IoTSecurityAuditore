# Panduan Uji Hardware — IoT Security Auditore (Kelompok 16)

Panduan lengkap menguji kode pada rangkaian fisik, siap untuk presentasi.
Mencakup 6 kategori OWASP wajib (I1, I2, I3, I6, I7, I9), kategori opsional
(I10 tamper), plus fitur Discovery + whitelist multi-target.

Urutan singkat: **Persiapan → Smoke test komponen → Upload firmware → Node-RED → Skenario OWASP → Demo Rentan vs Aman**.

---

## 0. Ringkasan dua ESP32

| | ESP32 #1 AUDITOR | ESP32 #2 SMARTNODE (target) |
| :-- | :-- | :-- |
| Folder kode utama | `auditor/IoTSecurityAuditor/` | `target/SmartNodeTarget/` |
| Smoke test | `hardware_test/auditor/AuditorHwTest/` | `hardware_test/target/TargetHwTest/` |
| Peran | Memindai & menilai keamanan | Perangkat yang diuji (bisa Rentan/Aman) |
| Komponen | OLED, 3 LED, buzzer, 2 tombol | 2 LED, saklar mode, LDR, SW-420 |

Keduanya tersambung ke **hotspot HP yang sama** dan **broker MQTT yang sama**.

---

## 1. Persiapan (lakukan sekali)

### 1.1 Hotspot Wi-Fi (PENTING — penyebab gagal paling umum)
ESP32 hanya mendukung **2,4 GHz**. Pastikan hotspot HP:
- Pita **2,4 GHz** (bukan 5 GHz). Di iPhone aktifkan **"Maximize Compatibility"**.
- Keamanan **WPA2** (bukan WPA3-only).
- Nama (SSID) & password cocok persis dengan yang diisi di firmware (huruf besar/kecil).

### 1.2 Broker MQTT
Proyek ini memakai **HiveMQ publik** `broker.hivemq.com:1883` (`USE_LOCAL_MOSQUITTO 0`, default di kedua firmware dan di node `Broker IoT16` Node-RED). Tidak perlu setup, syaratnya hotspot **punya internet**.

Mosquitto lokal (`USE_LOCAL_MOSQUITTO 1`) tetap tersedia sebagai cadangan bila internet hotspot bermasalah, lihat §11 B dan `nodered/mosquitto/README.md`.

### 1.3 Isi kredensial di firmware (file lokal, JANGAN di-commit)
Di **kedua** file config, ganti placeholder dengan nilai asli:
- `auditor/IoTSecurityAuditor/auditor_config.h` → `WIFI_SSID`, `WIFI_PASS`
- `target/SmartNodeTarget/target_config.h` → `WIFI_SSID`, `WIFI_PASS`

```c
#define WIFI_SSID  "nama_hotspot"
#define WIFI_PASS  "password_hotspot"
```
Kedua ESP32 (dan laptop Node-RED) harus berada di **hotspot yang sama**.

### 1.4 Toolchain — pakai **Arduino IDE** (disarankan, paling simpel)

Panduan ini memakai **Arduino IDE 2.x** supaya mudah dan bisa memantau **dua Serial Monitor sekaligus** (satu untuk tiap ESP32).

**Sekali setup:**
1. **Board ESP32:** File → Preferences → Additional Boards Manager URLs isi
   `https://raw.githubusercontent.com/espressif/arduino-esp32/gh-pages/package_esp32_index.json`
   → Boards Manager → cari **esp32** (by Espressif) → Install.
2. **Library** (Library Manager, ikon buku): pasang **Adafruit SSD1306**, **Adafruit GFX**, **PubSubClient**, **ArduinoJson**.
3. **Setelan board** (menu Tools, berlaku untuk tiap sketch yang di-upload):
   - Board: **ESP32 Dev Module**
   - Partition Scheme: **Huge APP (3MB No OTA/1MB SPIFFS)** ← WAJIB (Wi-Fi + BLE + MQTT)
   - Upload Speed: 921600 (turunkan ke 115200 bila upload gagal)
   - Port: pilih **COM** sesuai board yang sedang di-upload

> Membuka folder sketch: buka file `.ino`-nya langsung (mis. `auditor/IoTSecurityAuditor/IoTSecurityAuditor.ino`). Arduino IDE otomatis memuat semua file `.h`/`.cpp` di folder yang sama.

> ⚠️ Jika Partition Scheme masih *Default*, upload gagal karena firmware > 1,2 MB. Wajib **Huge APP**.

**Alternatif PlatformIO (VS Code):** File → Open Folder → pilih `auditor/` (ESP32 #1) atau `target/` (ESP32 #2). Tiap folder punya `platformio.ini` sendiri (core arduino-esp32 2.0.17, partisi huge_app, library terunduh otomatis dari `lib_deps`). Klik **Upload**, lalu Serial Monitor 115200.

### 1.5 Memantau DUA Serial Monitor sekaligus (Auditor + Target)

Arduino IDE 2.x punya satu Serial Monitor per jendela, jadi buka **dua jendela**:
1. Colok kedua ESP32 ke USB. Cek dua COM port di Tools → Port (mis. Auditor = COM5, Target = COM7). Catat mana yang mana (colok satu-satu untuk memastikan).
2. **Jendela 1 (Auditor):** buka `IoTSecurityAuditor.ino`, Tools → Port = COM Auditor, buka Serial Monitor (115200).
3. **Jendela 2 (Target):** File → **New Window**, buka `SmartNodeTarget.ino`, Tools → Port = COM Target, buka Serial Monitor (115200).
4. Susun dua jendela berdampingan → log Auditor dan Target terlihat bersamaan saat audit.

> Tiap jendela hanya boleh "pegang" satu port. Kalau upload bentrok ("port busy"), tutup Serial Monitor jendela lain dulu. Alternatif monitor kedua: aplikasi seperti PuTTY/termite pada COM satunya.

### 1.6 Perintah Serial di Target (ESP32 #2)
Ketik di Serial Monitor Target (line ending *Newline*):

| Perintah | Fungsi |
| :-- | :-- |
| `STATUS` | Tampilkan mode & status tiap proteksi |
| `HARDEN <NAMA\|ALL>` | Aktifkan proteksi tertentu (target restart) |
| `VULN <NAMA\|ALL>` | Nonaktifkan proteksi tertentu (target restart) |
| `TOKEN` | Tampilkan token API saat ini |
| `HELP` | Bantuan |

`NAMA` = `WIFI PORT AUTH API PRIV BLE MQTT TAMPER`. Saklar fisik = master Rentan/Aman; perintah Serial dipakai untuk skenario *partial hardening* (§5.4).

---

## 2. Tahap A — Smoke test komponen (sebelum firmware utama)

Tujuan: memastikan tiap komponen tersambung benar. Buka file `.ino` tes, Tools → Port = COM board itu, **Upload**, lalu baca Serial Monitor 115200.

### 2.1 Auditor — upload `hardware_test/auditor/AuditorHwTest/AuditorHwTest.ino`
| Uji | Cara | Expected |
| :-- | :-- | :-- |
| I2C/OLED | lihat Serial saat boot | `[I2C] 0x3C` ditemukan, `[OLED] OK`, layar PUTIH penuh 1 detik |
| LED | amati board | Hijau(19) → Kuning(18) → Merah(17) menyala bergantian |
| Buzzer | amati suara | Beep pendek saat tombol ditekan |
| Tombol START (GPIO4) | tekan | OLED/Serial `GPIO4 tekan ke-N`, LED hijau + beep |
| Tombol MODE (GPIO23) | tekan | OLED/Serial `GPIO23 tekan ke-N`, LED kuning + beep |

Gagal → cek wiring di `docs/WIRING.md` (SDA 21 / SCL 22 untuk OLED; LED ke GPIO 19/18/17; buzzer 16).

### 2.2 Target — upload `hardware_test/target/TargetHwTest/TargetHwTest.ino`
| Uji | Cara | Expected |
| :-- | :-- | :-- |
| Rail sensor (GPIO13) | boot | Serial menyatakan rail 3,3V ON |
| Saklar mode (GPIO34) | geser saklar | Serial berubah RENTAN (LOW) ↔ AMAN (HIGH) |
| LDR (GPIO35) | tutup/terangi LDR | Nilai ADC berubah (gelap ≠ terang) |
| SW-420 getar (GPIO32) | ketuk sensor | Serial mendeteksi getaran (opsional) |
| LED merah (25) / hijau (26) | amati | Menyala sesuai urutan tes |

Gagal → cek: GPIO13 harus OUTPUT HIGH (sumber 3,3V sensor), saklar pakai pull-up 10k eksternal, LDR pakai pembagi 10k.

> Setelah smoke test lolos, lanjut ke firmware utama.

---

## 3. Tahap B — Upload firmware utama (Arduino IDE)

Cara upload tiap board: buka file `.ino`-nya → Tools → Port = COM board itu → klik **Upload (→)**. Pakai dua jendela seperti §1.5 agar kedua Serial Monitor tetap terbuka.

1. **Target dulu** → di jendela Target, buka `target/SmartNodeTarget/SmartNodeTarget.ino`, pilih COM Target, Upload.
   Expected Serial saat boot:
   ```
   ===== SmartNode Testbed (ESP32 #2) — Kelompok 16 =====
   [STATE] Mode: VULNERABLE | flags=0x00 | saklar=RENTAN
   [I9] SoftAP RENTAN: SSID 'SmartNode_Default' (OPEN)
   [WIFI] Terhubung. IP target: 192.168.x.x | BSSID SoftAP: ...
   [I6] BLE memakai Public MAC ... (mudah dilacak)
   [I7] GATT TERBUKA tanpa pairing
   [I10] Deteksi tamper NONAKTIF (Mode Rentan)
   [HTTP] Server API aktif di port 80
   [I2] Port 23 (Telnet) & 8080 (Debug) TERBUKA
   [MQTT] Terhubung ke broker
   ```
   Di Mode Aman baris berubah menjadi `HARDENED | flags=0xFF`, `SoftAP AMAN 'SN-Kel16-Lab' (WPA2)`, `Random Address`, `GATT terlindungi`, `tamper SW-420 AKTIF`, `Port 23 & 8080 DITUTUP`.
2. **Auditor** → di jendela Auditor, buka `auditor/IoTSecurityAuditor/IoTSecurityAuditor.ino`, pilih COM Auditor, Upload.
   Expected Serial saat boot:
   ```
   ===== IoT Security Auditore (ESP32 #1) — Kelompok 16 =====
   [WL] Dimuat dari NVS: N perangkat diizinkan
   [WIFI] Menghubungkan ke '<hotspot>'.....
   [WIFI] Auditor IP: 192.168.x.x
   [SYS] Siap. Tekan tombol START (GPIO4) atau kirim perintah via Node-RED.
   [MQTT] Terhubung ke broker, subscribe command + announce
   [WL] Target SmartNode diumumkan & diizinkan -> 192.168.x.x
   ```
   OLED menampilkan layar **STANDBY**: `AUDITORE | MQTT:OK`, `Tgt: <ip>`, `Mode: FULL AUDIT`.

> Jika `[WIFI] Belum konek`, firmware mencetak diagnosa (daftar SSID 2,4 GHz, deteksi WPA3). Lihat Troubleshooting §8.

---

## 4. Tahap C — Node-RED

1. Pasang palette **`@flowfuse/node-red-dashboard`** (Manage palette → Install).
2. **Import** `nodered/flows.json` → **Deploy**.
3. Jika pakai Mosquitto lokal: buka node `Broker IoT16`, ganti Server ke IP laptop, Deploy.
4. Buka dashboard: `http://localhost:1880/dashboard/audit`.

Panel dashboard: Remote Control (tombol), Security Score (gauge), OWASP Matrix (6 kartu), Remediation (tabel), Trend (grafik), Status, **Discovery & Daftar Izin Audit**.

---

## 5. Tahap D — Skenario uji OWASP (inti presentasi)

Set target ke **Mode Rentan** (geser saklar GPIO34 ke LOW; LED merah target menyala).

> ⚠️ **Tunggu target online dulu.** Setiap saklar digeser, target **restart** (`[STATE] Saklar dipindah ... Restart dalam 1 detik`) lalu butuh ±5–15 detik untuk tersambung ulang. Tekan START **setelah** Serial Target menampilkan `[WIFI] Terhubung` dan `[MQTT] Terhubung`, dan Serial Auditor menampilkan `[WL] Target SmartNode diumumkan & diizinkan`.
> Bila START ditekan terlalu cepat, *reachability guard* Auditor mendeteksi target offline: fase Wi-Fi/HTTP/MQTT dilewati, Serial mencetak `AUDIT TIDAK LENGKAP: target offline, hanya BLE diuji`, OLED menampilkan layar `SCAN TIMEOUT!`, dan laporan berlabel `TAK TERJANGKAU` (bukan skor SECURE palsu). Cukup tunggu lalu audit ulang.

Mulai audit:
- **dari tombol:** tekan START (GPIO4) di Auditor, atau
- **dari Node-RED:** klik **Start Full Audit**.

Selama audit, OLED Auditor menampilkan progress (`Step 1/3 WiFi & Port` → `2/3 HTTP & MQTT` → `3/3 BLE`), LED kuning berkedip. Hasil akhir muncul di OLED (matriks 2 kolom), LED (hijau/kuning/merah), buzzer (1/2/3 beep), dan dashboard.

Expected **Mode Rentan**: skor rendah (CRITICAL), semua/mayoritas FAIL.

### 5.1 Rincian per kategori

| OWASP | Yang diuji | Cara verifikasi | Expected (Rentan) | Expected (Aman) |
| :-- | :-- | :-- | :-- | :-- |
| **I1 Weak Password** | Login `admin:admin` di `/login` target | Serial Auditor `[I1] FAIL login bawaan admin:admin diterima` | FAIL (-20) | PASS (kredensial kuat + lockout 3x) |
| **I2 Insecure Services** | Port terbuka (23/80/1883/8080/8266) | Serial `[I2] Port terbuka: ...` | FAIL bila Telnet(23)/debug(8080) ada | PASS (hanya port perlu) |
| **I3 Insecure API** | `/config` tanpa token membocorkan `wifi_pass`/`admin_pass` | Serial `[I3] FAIL ... bocorkan data sensitif` | FAIL (-20) | PASS (wajib token, rate-limit, pass disamarkan) |
| **I6 Privacy** | Nama BLE `SN_Owner_Budi` + MAC publik membocorkan identitas | Serial `[I6] ... identitas bocor` | FAIL (-10) | PASS (nama generik `SmartNode`, random MAC) |
| **I7 Insecure Transfer** | MQTT sensor plaintext (`ldr_raw`) & GATT BLE dibaca tanpa pairing | Serial `[I7] MQTT sensor plaintext` / `GATT ... tanpa pairing` | FAIL (-20) | PASS (AES-128 MQTT, BLE butuh passkey) |
| **I9 Insecure Default** | SoftAP `SmartNode_Default` OPEN + SSID bawaan | Serial `[I9] AP ... OPEN + SSID default` | FAIL (-15) | PASS (`SN-Kel16-Lab` WPA2) |

### 5.2 Opsional (dari 10 OWASP)

| OWASP | Yang diuji | Cara | Expected |
| :-- | :-- | :-- | :-- |
| **I10 Lack of Physical Hardening (tamper)** | Sensor getar SW-420 (GPIO32) | **Goyang/guncang** target saat Mode Aman (ketukan tunggal sengaja diabaikan) | Serial `[I10] TAMPER TERDETEKSI (N pulsa)! ... dikunci 10 detik`, LED target kedip cepat, HTTP membalas `423 Locked`, BLE write ditolak, publish `iot16/smartnode/alert` |

> Catatan: alat menilai 6 kategori (I1,I2,I3,I6,I7,I9). I10 ditunjukkan dari sisi **target** (reaksi tamper), bukan skor Auditor — bagus sebagai nilai tambah presentasi.

### 5.3 Fitur multi-target (Discovery + Whitelist consent)
1. Di dashboard panel **Discovery**, klik **Scan Perangkat (pasif)**.
2. Expected: tabel terisi perangkat WiFi/BLE/mDNS di sekitar; OLED Auditor menampilkan layar daftar perangkat. SmartNode bertanda `*`.
3. Klik **Izinkan** pada perangkat ber-IP milik sendiri → Serial `[WL] + <ip> diizinkan`. Hanya yang diizinkan yang bisa diaudit aktif.
4. Restart Auditor → Serial `[WL] Dimuat dari NVS: N` membuktikan daftar tersimpan di flash.

### 5.4 Partial hardening (akurasi tanpa false positive)
Target di Mode Rentan, lalu di Serial Target ketik `HARDEN WIFI`, tunggu restart & online, lalu `HARDEN AUTH`. Audit ulang.

| Ekspektasi | Hasil |
| :-- | :-- |
| I9 & I1 → PASS; I2/I3/I6/I7 tetap FAIL; tidak ada false positive | |
| Skor naik dari CRITICAL ke rentang lebih tinggi | |

### 5.5 Hasil uji nyata (6 Des 2026, broker HiveMQ)

| Kondisi | Hasil Serial Auditor | Skor |
| :-- | :-- | :-- |
| Mode Rentan, target online | I9 FAIL (AP OPEN + SSID default), I1 FAIL (`admin:admin` diterima), I3 FAIL (`/config` bocor), I7 FAIL (MQTT plaintext), I6 FAIL (Public MAC) | **15/100 CRITICAL** |
| Mode Rentan, run lain | I2 FAIL (port 23, 80, 8080 terbuka), I9/I7/I6 FAIL | 40/100 CRITICAL |
| Mode Aman | I9 PASS (WPA2, SSID non-default), I2/I1/I3 PASS, I6 PASS (Random MAC), I7 PASS (GATT butuh pairing) | **100/100 SECURE** |

> Run Mode Rentan yang sempat menghasilkan banyak PASS terjadi saat target masih reboot setelah saklar digeser (alasan PASS `Tidak ada layanan HTTP`, `Broker MQTT tak terjangkau`). Kasus ini sekarang ditangani *reachability guard* (lihat catatan di awal §5).

---

## 6. Tahap E — Demo Rentan → Aman (grafik Trend)

1. Audit saat **Mode Rentan** → catat skor rendah (CRITICAL, merah).
2. Geser saklar target ke **Mode Aman** (LED hijau target). Tunggu sampai target online lagi (`[WIFI] Terhubung` + `[MQTT] Terhubung` di Serial Target, ±5–15 dtk).
3. Audit lagi → skor naik (SECURE/WARNING, hijau).
4. Panel **Trend** menampilkan dua titik (before vs after) → bukti efektivitas hardening. Ini klimaks presentasi.

Tombol lain Node-RED: **BLE Audit Only** (uji I6/I7 saja), **Mute Buzzer**, **Reset Status**.

---

## 7. Fitur tambahan yang bisa ditunjukkan
- **Batal audit:** tekan START saat audit berjalan → OLED `AUDIT DIBATALKAN`.
- **Timeout:** matikan target saat audit → `xScanTimeoutTimer` (fase jaringan 40 dtk, BLE 20 dtk) → OLED `SCAN TIMEOUT` → hasil berlabel `TIDAK LENGKAP`, Auditor tidak hang.
- **Reachability guard:** matikan target sebelum audit → `AUDIT TIDAK LENGKAP`, label `TAK TERJANGKAU`, tidak dinilai SECURE.
- **Hemat daya:** diamkan 60 dtk → OLED `MODE HEMAT DAYA`, panel mati (light sleep). Tekan START untuk bangun.
- **Detail temuan:** di layar hasil, tekan MODE (B2) untuk melihat detail tiap FAIL per halaman.

### 7.1 Uji performa FreeRTOS & memori

| Uji | Cara | Ekspektasi | Hasil |
| :-- | :-- | :-- | :-- |
| Responsivitas ISR | Tekan START saat scan berjalan | Audit langsung dibatalkan (< 50 ms) | |
| Anti memory-leak | Catat `Heap=` di log `[SYS]` sebelum & sesudah 10 audit | Selisih stabil (tidak terus turun) | |
| Anti-hang (timeout) | Matikan ESP32 #2 saat audit | Timeout per fase, hasil `TIDAK LENGKAP`, Auditor tidak hang | |
| Stack high-water | `uxTaskGetStackHighWaterMark` tiap task | Sisa > 0 | |

> Auditor mencetak heap secara berkala (`[SYS] Fase=... Heap=...`). Catat untuk tabel.

### 7.2 Uji daya (Modul 8), estimasi tanpa USB tester

| Kondisi | Arus tipikal (datasheet ESP32) |
| :-- | :-- |
| Active scanning (Wi-Fi + BLE) | ±120–240 mA |
| Idle / Light Sleep | ±0,8–2 mA |

Auditor masuk Light Sleep setelah 60 dtk idle (`[PWR] Idle 60s -> LIGHT SLEEP`) dan bangun saat START ditekan (`[PWR] Bangun dari light sleep`). Untuk angka riil, sisipkan USB ammeter bila tersedia.

---

## 8. Troubleshooting

| Gejala | Kemungkinan sebab | Solusi |
| :-- | :-- | :-- |
| `[WIFI] Belum konek` | Hotspot 5 GHz / WPA3 / nama salah | Pakai 2,4 GHz, WPA2, "Maximize Compatibility" (iPhone); cek huruf besar/kecil SSID. Baca daftar SSID di diagnosa Serial |
| OLED gelap | Alamat bukan 0x3C / kabel SDA-SCL | Cek I2C scan di smoke test; pastikan SDA 21, SCL 22, VCC 3,3V |
| `MQTT:OFF` terus | Broker tak terjangkau | HiveMQ butuh internet di hotspot; atau pakai Mosquitto lokal + izinkan Windows Firewall |
| Dashboard kosong | Palette salah / belum Deploy | Pakai `@flowfuse/node-red-dashboard` (Dashboard 2.0), Deploy ulang |
| Target tak terlihat saat audit | Beda hotspot / announce belum masuk | Pastikan dua ESP32 di hotspot & broker sama; tunggu announce; cek `iot16/smartnode/announce` |
| Semua I* `SKIP` | Target di luar whitelist | SmartNode auto-whitelist lewat announce; untuk target lain Izinkan dulu via Discovery |
| Skor tak berubah setelah Mode Aman | Target belum re-init | Tunggu `[WIFI] Terhubung` + `[MQTT] Terhubung` di Serial Target sebelum audit ulang |
| Mode Rentan tapi banyak PASS / `AUDIT TIDAK LENGKAP` | Target masih reboot setelah saklar digeser | Tunggu target online & announce masuk, lalu audit ulang (lihat catatan §5) |
| Tamper terpicu terus | Ambang pulsa terlalu rendah | Naikkan `TAMPER_PULSE_MIN` di `target_config.h`; putar pot SW-420 sampai LED modul mati saat diam |
| Tamper tak pernah terpicu | Ambang terlalu tinggi / pot terlalu kebal | Turunkan `TAMPER_PULSE_MIN`; guncang lebih lama (bukan ketukan tunggal) |
| Dashboard Node-RED kosong | Flow lama (properti Dashboard 2.0 belum lengkap) | Hapus flow lama, impor ulang `nodered/flows.json` terbaru → Deploy → buka `/dashboard/audit` |
| Task watchdog `CPU 0: Cloud` / `MqttCli` | Broker lambat, PubSubClient menunggu CONNACK tanpa jeda | Sudah dibatasi `setSocketTimeout(3)`; upload firmware terbaru |
| Upload gagal | Partisi/port salah | Board ESP32 Dev Module, Huge APP; tahan BOOT saat upload bila perlu |
| Compile `PubSubClient` tak ketemu (Arduino) | Library belum terpasang | Install via Library Manager atau pakai PlatformIO |

Cek cepat lalu lintas MQTT dari laptop:
```powershell
mosquitto_sub -h broker.hivemq.com -t "iot16/#" -v
```

---

## 9. Checklist komponen (BOM) vs pengujian

**Auditor (ESP32 #1):** OLED ✓(I2C/tampilan) · LED hijau/kuning/merah ✓(skor) · buzzer ✓(pola risiko) · tombol START ✓(mulai/batal/wakeup) · tombol MODE ✓(ganti mode/detail/mute).

**Target (ESP32 #2):** saklar mode ✓(Rentan/Aman) · LED merah/hijau ✓(indikator mode) · LDR ✓(data sensor I7) · SW-420 ✓(tamper I10, opsional) · GPIO13 ✓(rail sensor).

Setiap komponen tercakup minimal satu skenario di atas.

---

## 10. Checklist kesiapan presentasi
- [ ] Dua jendela Arduino IDE, dua Serial Monitor (Auditor & Target) terbuka berdampingan.
- [ ] Dua ESP32 menyala, tersambung hotspot & broker sama (OLED `MQTT:OK`).
- [ ] Smoke test kedua board lolos.
- [ ] Node-RED dashboard terbuka, semua panel tampil.
- [ ] Audit Mode Rentan → skor CRITICAL, 6 kategori FAIL tampil benar.
- [ ] Geser ke Mode Aman → skor naik, grafik Trend dua titik.
- [ ] Discovery → tabel terisi, uji tombol Izinkan/Cabut.
- [ ] Tamper SW-420 (I10) → guncang target, Serial `TAMPER TERDETEKSI`, LED target kedip cepat.
- [ ] Siapkan narasi etika: audit dibatasi whitelist (consent), hanya testbed sendiri.

---

## 11. Setup lingkungan demo (HiveMQ + Node-RED + I10 aktif)

### A. Pasang Node-RED + Dashboard 2.0 (dari nol)
1. Install **Node.js LTS** dari <https://nodejs.org> (Windows) atau `sudo apt install nodejs npm` (WSL Ubuntu).
2. Install: `npm install -g --unsafe-perm node-red` (di WSL pakai `sudo`).
3. Jalankan: `node-red` (biarkan jendela terbuka). Buka <http://localhost:1880>.
4. Menu ☰ → **Manage palette** → **Install** → cari `@flowfuse/node-red-dashboard` → Install.
5. Menu ☰ → **Import** → pilih `nodered/flows.json` → Import → **Deploy**.
6. Node `Broker IoT16` sudah berisi `broker.hivemq.com:1883`, sama dengan firmware. Tidak perlu diubah.
7. Buka dashboard: <http://localhost:1880/dashboard/audit>.

### B. (Cadangan) Mosquitto lokal & arahkan firmware
Pakai hanya bila internet hotspot bermasalah. Kedua ESP32 harus di-upload ulang dengan `USE_LOCAL_MOSQUITTO 1`.
1. Install Mosquitto (<https://mosquitto.org/download/>).
2. Jalankan dengan config repo:
   ```powershell
   cd "C:\Program Files\mosquitto"
   .\mosquitto.exe -c "D:\FINPRO IoT\IOT16-IoTSecurityAuditore\nodered\mosquitto\mosquitto.conf" -v
   ```
   Izinkan **Windows Firewall** (jaringan Private) saat diminta.
3. Cari IP laptop di hotspot: `ipconfig | findstr IPv4`.
4. Di **kedua** file config (lokal, jangan commit) set:
   ```c
   #define USE_LOCAL_MOSQUITTO  1
   #define MQTT_HOST  "<IP_LAPTOP>"   // mis. hasil ipconfig
   ```
   File: `auditor_config.h` dan `target_config.h`.
5. Di Node-RED, buka node **Broker IoT16** → Server = `<IP_LAPTOP>`, Port `1883` → Deploy.
6. Uji broker dari laptop:
   ```powershell
   cd "C:\Program Files\mosquitto"
   .\mosquitto_sub.exe -h localhost -t "iot16/#" -v
   ```
   Harus muncul pesan dari kedua ESP32.

> **PENTING (hotspot HP):** banyak hotspot HP mengaktifkan *AP/client isolation* yang memblokir komunikasi antar-perangkat. Dengan Mosquitto lokal, laptop + 2 ESP32 harus bisa saling "melihat". Jika `mqtt_sub` tak menerima apa pun padahal Wi-Fi tersambung, matikan isolation di pengaturan hotspot, atau pakai router/Wi-Fi biasa, atau sementara pakai HiveMQ publik.

### C. I10 tamper (SW-420) — ikut didemokan
1. Pastikan SW-420 terpasang: DO → GPIO32, VCC dari rail GPIO13, GND bersama.
2. Set target ke **Mode Aman** (saklar HIGH).
3. **Guncang** sensor beberapa saat → Serial target `[I10] TAMPER TERDETEKSI (N pulsa)! Layanan HTTP/BLE dikunci 10 detik`, target publish `iot16/smartnode/alert`.
4. Ketukan tunggal sengaja **tidak** memicu tamper. Firmware menghitung pulsa SW-420 per jendela `TAMPER_WINDOW_MS` (250 ms) dan baru mengunci bila ≥ `TAMPER_PULSE_MIN` pulsa (default 20). Lama kunci = `TAMPER_LOCK_MS` (10 dtk), jeda picu ulang = `TAMPER_REARM_MS` (3 dtk). Semua di `target_config.h`.
5. Kalibrasi: putar pot modul SW-420 sampai LED DO-nya **mati saat diam**, lalu sesuaikan `TAMPER_PULSE_MIN` memakai angka `N pulsa` di log. Pot saja tidak cukup karena output DO SW-420 memang digital 0/1.

### D. Urutan nyalakan saat demo
1. Laptop: jalankan Node-RED, buka dashboard (Mosquitto hanya bila pakai cadangan §11 B).
2. Nyalakan **Target** (tunggu `announce` terkirim).
3. Nyalakan **Auditor** (tunggu `MQTT:OK` + target auto-whitelist).
4. Mulai skenario di Tahap D–E.
