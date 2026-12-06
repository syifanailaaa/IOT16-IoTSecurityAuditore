# IOT16 - IoT Security Auditore

> Proyek Akhir Praktikum Internet of Things (IoT) 2026 **Kelompok 16**

Sistem audit keamanan IoT portabel berbasis **dua ESP32 + FreeRTOS**. ESP32 #1
(*Auditor*) memindai kerentanan ESP32 #2 (*SmartNode Testbed*) berdasarkan **6 dari 10
kategori OWASP IoT Top 10**, menghitung **Security Score (0–100)**, menampilkannya lewat
**OLED + LED + Buzzer**, dan melaporkannya ke **Node-RED SOC Dashboard** via **MQTT** dua arah.

> **Catatan etika:** alat ini murni untuk **audit defensif & edukasi**. Pemindaian aktif hanya boleh menyentuh perangkat yang ada di *whitelist* (persetujuan/*consent* operator, disimpan di NVS). Secara default isinya hanya **testbed kelompok sendiri (ESP32 #2)**, bukan jaringan kampus atau perangkat pihak lain.

---

## Anggota Kelompok 16

| No | Nama | NPM | GitHub | Peran | Modul Fokus |
| :- | :-- | :-- | :-- | :-- | :-- |
| 1 | Syifa Naila Maulidya | 2406436940 | `syifanailaaa` | RTOS Core, Sync & Local UI | 1, 2, 4 |
| 2 | Akbar Anvasa Faraby | 2406405361 | `Aksara-AAF` | Network Audit Engine & Queue/MQTT | 3, 7 |
| 3 | Muhammad Daffa Rizki | 2406402050 | `mdaffrzk1` | BLE Audit & SmartNode Testbed | 6 + ESP32 #2 |
| 4 | Zhafarrel Alvarezqi Pradsandhanna K | 2406404945 | `zhafarrel` | Timer/ISR, Power & Node-RED SOC | 5, 8, 9 |

---

## 1. Introduction

### Problem Statement
Perangkat IoT di rumah, lab, dan kantor sering dipakai dengan konfigurasi tidak aman, misalnya menggunakan
kredensial bawaan (*default password*), layanan jaringan terbuka tanpa autentikasi, pengiriman
data *plaintext* (HTTP/MQTT), dan layanan BLE yang bisa dibaca/ditulis tanpa izin. **OWASP**
menstandarkan risiko ini lewat **OWASP IoT Top 10**, tetapi audit awal biasanya menuntut laptop
dengan *tools* kompleks (Nmap/Wireshark) yang kurang praktis untuk inspeksi lapangan cepat.

### Proposed Solution
**IoT Security Auditore**: alat audit keamanan IoT **portabel** berbasis ESP32 + FreeRTOS yang
otomatis memindai kerentanan perangkat target, menghitung *Security Score*, dan menyajikan laporan
beserta rekomendasi perbaikan secara *real-time*. Agar legal, etis, dan terukur, sistem terdiri
dari **dua perangkat**:
- **ESP32 #1 — Auditor:** pemindai Wi-Fi, TCP port, HTTP API, MQTT, dan BLE.
- **ESP32 #2 — SmartNode Testbed:** simulasi perangkat IoT dengan saklar fisik untuk berpindah
  **Mode Rentan ↔ Mode Aman**, sebagai sasaran uji yang sah.

Auditor juga bisa melakukan **Discovery pasif** (Wi-Fi, BLE, mDNS) untuk menemukan perangkat lain
di sekitar. Perangkat temuan baru boleh diaudit aktif setelah operator menekan **Izinkan** di
dashboard (*whitelist consent*).

### Acceptance Criteria
1. Auditor mendeteksi 6 kategori OWASP (I1, I2, I3, I6, I7, I9) pada target dan menghitung skor 0–100.
2. Mode Rentan → skor CRITICAL; Mode Aman → skor SECURE; partial hardening terdeteksi akurat
   tanpa *false positive*.
3. Target yang sedang offline tidak boleh dinilai SECURE (*reachability guard*).
4. Hasil tampil di OLED/LED/Buzzer **dan** Node-RED Dashboard; kendali jarak jauh berfungsi.
5. Berjalan di atas FreeRTOS dual-core tanpa *hang*, *deadlock*, atau *memory leak*.
6. Audit aktif hanya ke perangkat di whitelist (etika & *consent*).

### Pemetaan OWASP IoT Top 10
| Kode | Kategori | Cakupan | Penalti |
| :-- | :-- | :-: | :-: |
| I1 | Weak/Guessable/Hardcoded Passwords | Aktif | −20 |
| I2 | Insecure Network Services | Aktif | −15 |
| I3 | Insecure Ecosystem Interfaces | Aktif | −20 |
| I6 | Insufficient Privacy Protection | Aktif | −10 |
| I7 | Insecure Data Transfer & Storage | Aktif | −20 |
| I9 | Insecure Default Settings | Aktif | −15 |
| I10 | Lack of Physical Hardening | Opsional (SW-420, sisi target) | tidak dinilai |
| I4, I5, I8 | — | *Out of scope* | — |

`Security Score = max(0, 100 − Σ penalti)` → **80–100** SECURE · **50–79** WARNING · **0–49** CRITICAL.

---

## 2. Implementation

### Arsitektur
```
[ESP32 #2 SmartNode]  --Wi-Fi/Port/HTTP/MQTT/BLE-->  [ESP32 #1 Auditor]  --MQTT-->  [Node-RED SOC]
  saklar Rentan/Aman                                   FreeRTOS dual-core            gauge, matrix,
  LDR + SW-420                                          OLED+LED+Buzzer              remediation, remote
```
Wiring tiap ESP32: [`docs/WIRING.md`](docs/WIRING.md) (versi visual [`docs/wiring.html`](docs/wiring.html)).
Rancangan layar OLED: [`docs/OLED_UI.md`](docs/OLED_UI.md).

### Foto Rangkaian
Atas: ESP32 #2 SmartNode (saklar mode, LDR, SW-420, LED merah/hijau). Bawah: ESP32 #1 Auditor
(tombol START & MODE, OLED, LED hijau/kuning/merah, buzzer).

| Rangkaian kedua ESP32 | Saat audit berjalan |
| :-: | :-: |
| ![Rangkaian SmartNode (atas) dan Auditor (bawah)](docs/img/rangkaian.jpg) | ![Auditor menjalankan audit fase BLE, target Mode Aman](docs/img/rangkaian_menyala.jpg) |

Foto kanan: target pada Mode Aman (LED hijau), OLED Auditor menampilkan `AUDIT BERJALAN... Step 3/3: BLE`.

### Alur Audit (Auditor)
1. **Trigger**: tombol START (ISR → semaphore) atau perintah `START_FULL_AUDIT` dari Node-RED.
2. **Reachability guard**: koordinator mencoba TCP connect ke IP target. Bila target offline
   (mis. baru reboot setelah saklar digeser), fase Wi-Fi/HTTP/MQTT dilewati dan laporan
   berlabel `TAK TERJANGKAU`, bukan skor SECURE palsu.
3. **Fase jaringan** (task `NetAud`, Core 0): I9 scan SSID → I2 TCP port probe → I1 kredensial
   default + I3 endpoint API → I7 MQTT plaintext.
4. **Fase BLE** (task `BleAud`, Core 0): I6 alamat/nama BLE → I7 GATT tanpa pairing.
   Fase Wi-Fi dan BLE bergantian memakai radio lewat `xRadioMutex`.
5. **Scoring** (Core 1): temuan dari `xFindingQueue` → `Score = max(0, 100 − Σ penalti)`.
6. **Output**: OLED + LED + buzzer, laporan JSON ke MQTT `iot16/auditore/report` → Node-RED.
7. **Idle 60 dtk** → light sleep, bangun lewat tombol START.

### Fitur Target (SmartNode)
- Saklar fisik Rentan/Aman (debounce, restart dengan flag di RTC memory), LED indikator.
- Mode Rentan: SoftAP OPEN `SmartNode_Default`, login `admin:admin`, `/config` bocor, Telnet & port
  debug terbuka, BLE Public MAC + nama pemilik, GATT tanpa pairing, MQTT plaintext.
- Mode Aman: WPA2 `SN-Kel16-Lab`, kredensial kuat + lockout, API wajib token + rate-limit,
  port tak perlu ditutup, BLE random address + passkey, sensor MQTT dienkripsi AES-128.
- **Tamper I10** (Mode Aman): ISR SW-420 menghitung pulsa; tamper baru dianggap terjadi bila
  ≥ `TAMPER_PULSE_MIN` pulsa dalam 250 ms (ketukan tunggal diabaikan). HTTP & BLE dikunci
  `TAMPER_LOCK_MS` (10 dtk) dan alert dikirim ke `iot16/smartnode/alert`.

### Pemetaan Modul Praktikum (9 modul)
| Modul | Penerapan |
| :-- | :-- |
| 1 SMP/RTOS | Dual-core: Core 0 radio/jaringan, Core 1 skor & UI |
| 2 Task Mgmt | `xTaskCreatePinnedToCore`, `vTaskSuspend/Resume`, prioritas tetap |
| 3 Memory & Queue | `AuditFinding_t` via Queue, pantau heap/stack |
| 4 Deadlock & Sync | `xRadioMutex`, `xReportMutex`, urutan lock + timeout |
| 5 Software Timer | `xScanTimeoutTimer`, `xIdleSleepTimer`, ISR tombol |
| 6 Bluetooth & BLE | Auditor = BLE client; Target = BLE server (Rentan vs Aman) |
| 7 MQTT/HTTP/WiFi | Scan Wi-Fi, port probe, HTTP auth/API, MQTT plaintext |
| 8 Power Mgmt | Light sleep + wakeup tombol pada Auditor |
| 9 IoT Platforms | Node-RED SOC Dashboard + remote control |

### Struktur Repositori
```
auditor/        ESP32 #1 Auditor (PlatformIO; sketch di auditor/IoTSecurityAuditor/)
target/         ESP32 #2 SmartNode (PlatformIO; sketch di target/SmartNodeTarget/)
hardware_test/  sketch smoke test komponen tiap board (OLED, LED, tombol, sensor)
nodered/        flows.json Dashboard 2.0 + konfigurasi Mosquitto (cadangan)
docs/           TEST_HARDWARE (setup, upload & uji), WIRING, OLED_UI, img/ (foto rangkaian)
```

### Cara Build & Upload
Core **arduino-esp32 2.0.17**, partisi **Huge APP (3MB No OTA)**. Langkah rinci, smoke test,
dan skenario uji: [`docs/TEST_HARDWARE.md`](docs/TEST_HARDWARE.md).

- **Arduino IDE:** buka `auditor/IoTSecurityAuditor/IoTSecurityAuditor.ino`
  (atau `target/SmartNodeTarget/SmartNodeTarget.ino`) → Board *ESP32 Dev Module*,
  Partition Scheme *Huge APP* → Upload. Library: Adafruit SSD1306, Adafruit GFX, PubSubClient, ArduinoJson.
- **PlatformIO:** buka folder `auditor/` (atau `target/`) → Build → Upload.

Sebelum upload, isi Wi-Fi hotspot di `auditor/IoTSecurityAuditor/auditor_config.h` dan
`target/SmartNodeTarget/target_config.h` (jangan di-commit). Broker default
**HiveMQ publik** `broker.hivemq.com:1883`; Node-RED: [`nodered/README.md`](nodered/README.md).

---

## 3. Testing and Evaluation

### Skenario Fungsional
1. **Target Mode Rentan** → tunggu target online, jalankan audit (tombol fisik / Node-RED) →
   celah terdeteksi, skor CRITICAL, LED merah, buzzer 3×, laporan tampil di OLED & Dashboard.
2. **Target Mode Aman** (geser saklar, tunggu target online lagi) → audit ulang → celah
   tertutup, skor SECURE, LED hijau.
3. **Partial Hardening** (mis. `HARDEN WIFI` + `HARDEN AUTH` lewat Serial target) → hanya
   kategori yang masih terbuka yang FAIL, tanpa *false positive*.
4. **Target offline** → *reachability guard* melaporkan `TAK TERJANGKAU`, bukan SECURE.
5. **Tamper I10** → guncang target Mode Aman → layanan dikunci, alert MQTT terkirim.

### Hasil Uji (6 Desember 2026, broker HiveMQ)
| Kondisi | Temuan FAIL | Skor |
| :-- | :-- | :-- |
| Mode Rentan | I1 (`admin:admin` diterima), I3 (`/config` bocor), I6 (Public MAC), I7 (MQTT plaintext), I9 (AP OPEN + SSID default) | **15/100 CRITICAL** |
| Mode Rentan (run lain) | I2 (port 23, 80, 8080), I6, I7, I9 | 40/100 CRITICAL |
| Mode Aman | tidak ada | **100/100 SECURE** |

Selisih skor antar-run Mode Rentan berasal dari kategori yang terlewat saat target belum
sepenuhnya online; hal ini mendorong penambahan *reachability guard*. Waktu audit penuh
±20–28 detik (Wi-Fi + BLE).

### Uji FreeRTOS, Memori & Daya
- ISR tombol START tetap responsif saat *network scan* (audit langsung dibatalkan).
- `xScanTimeoutTimer` membatasi tiap fase (jaringan 40 dtk, BLE 20 dtk) agar Auditor tidak *hang*;
  bila ada kategori yang belum sempat diuji, hasil berlabel `TIDAK LENGKAP`, bukan SECURE.
- *Free heap* dipantau tiap siklus (`[SYS] ... Heap=`); light sleep setelah 60 dtk idle.

Skenario lengkap, ekspektasi, dan troubleshooting: [`docs/TEST_HARDWARE.md`](docs/TEST_HARDWARE.md).

---

## 4. Conclusion

IoT Security Auditore membuktikan bahwa audit awal OWASP IoT Top 10 dapat dilakukan oleh perangkat
*embedded* portabel berbiaya rendah. Dengan FreeRTOS dual-core, enam kategori kerentanan diperiksa
secara paralel dan aman, lalu diubah menjadi *Security Score* yang mudah dipahami. Perbandingan
Mode Rentan vs Mode Aman memperlihatkan secara konkret pentingnya *hardening* perangkat IoT:
kredensial kuat, penutupan layanan tak perlu, enkripsi data, proteksi privasi BLE, dan konfigurasi
default yang aman.

Pengujian juga menunjukkan bahwa alat audit harus bisa membedakan "aman" dengan "tidak
terjangkau". Karena itu ditambahkan *reachability guard* agar target yang offline tidak
dinilai SECURE. Pengembangan berikutnya: perbaikan tampilan grafik Trend di dashboard,
optimasi memori heap Auditor saat MQTT dan BLE aktif bersamaan, serta audit multi-target
berurutan untuk beberapa perangkat sekaligus.

---

## 5. References
1. Digilab, "Modul Praktikum Internet of Things," Departemen Teknik Elektro, Universitas Indonesia 2026.
2. Basil Alawi S.Taher, "OWASP Top 10 Internet of Things 2018," SANS Internet Storm Center, 2018. https://isc.sans.edu/diary/24468 (accessed Dec. 06, 2026).
3. "Espressif Documentation," Espressif.com, 2025. https://documentation.espressif.com/esp32_technical_reference_manual_en.pdf (accessed Dec. 06, 2026).
4. "The FreeRTOS™ Reference Manual." Accessed: Dec. 06, 2026. [Online]. Available: https://www.freertos.org/media/2018/FreeRTOS_Reference_Manual_V10.0.0.pdf
5. "Bluetooth Core Specification," Bluetooth.com, 2025. https://www.bluetooth.com/wp-content/uploads/Files/Specification/HTML/Core-54/out/en/index-en.html (accessed Dec. 06, 2026).
