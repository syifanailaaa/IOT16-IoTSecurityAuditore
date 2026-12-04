# IOT16 - IoT Security Auditore

> Proyek Akhir Praktikum Internet of Things (IoT) 2026 **Kelompok 16**

Sistem audit keamanan IoT portabel berbasis **dua ESP32 + FreeRTOS**. ESP32 #1
(*Auditor*) memindai kerentanan ESP32 #2 (*SmartNode Testbed*) berdasarkan **6 dari 10
kategori OWASP IoT Top 10**, menghitung **Security Score (0–100)**, menampilkannya lewat
**OLED + LED + Buzzer**, dan melaporkannya ke **Node-RED SOC Dashboard** via **MQTT** dua arah.

> **Catatan etika:** alat ini murni untuk **audit defensif & edukasi**. Semua pemindaian aktif dibatasi *whitelist* di firmware sehingga **hanya menyentuh perangkat testbed kelompok sendiri (ESP32 #2)**, bukan jaringan kampus atau perangkat pihak lain.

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

### Acceptance Criteria
1. Auditor mendeteksi 6 kategori OWASP (I1, I2, I3, I6, I7, I9) pada target dan menghitung skor 0–100.
2. Mode Rentan → skor CRITICAL; Mode Aman → skor SECURE; partial hardening terdeteksi akurat
   tanpa *false positive*.
3. Hasil tampil di OLED/LED/Buzzer **dan** Node-RED Dashboard; kendali jarak jauh berfungsi.
4. Berjalan di atas FreeRTOS dual-core tanpa *hang*, *deadlock*, atau *memory leak*.

### Pemetaan OWASP IoT Top 10
| Kode | Kategori | Cakupan | Penalti |
| :-- | :-- | :-: | :-: |
| I1 | Weak/Guessable/Hardcoded Passwords | Aktif | −20 |
| I2 | Insecure Network Services | Aktif | −15 |
| I3 | Insecure Ecosystem Interfaces | Aktif | −20 |
| I6 | Insufficient Privacy Protection | Aktif | −10 |
| I7 | Insecure Data Transfer & Storage | Aktif | −20 |
| I9 | Insecure Default Settings | Aktif | −15 |
| I10 | Lack of Physical Hardening | Opsional (SW-420) | status |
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
Diagram & detail lengkap: lihat [`../SecAudit-ESP.md`](../SecAudit-ESP.md) (dokumen rancangan).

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
auditor/     ESP32 #1 (PlatformIO; sketch di auditor/IoTSecurityAuditor/)
target/      ESP32 #2 (PlatformIO; sketch di target/SmartNodeTarget/)
nodered/     flows.json + konfigurasi Mosquitto
docs/        wiring, skenario pengujian, panduan commit
```

### Cara Build & Upload
Dua cara (pilih salah satu); keduanya memakai core **arduino-esp32 2.0.17** dan partisi
**Huge APP (3MB No OTA)**. Langkah rinci: [`docs/SETUP.md`](docs/SETUP.md).

- **PlatformIO:** buka folder `auditor/` (atau `target/`) → Build → Upload.
- **Arduino IDE:** buka `auditor/IoTSecurityAuditor/IoTSecurityAuditor.ino`
  (atau `target/SmartNodeTarget/SmartNodeTarget.ino`) → pilih board *DOIT ESP32 DEVKIT V1*,
  Partition Scheme *Huge APP* → Upload.

Sebelum upload, isi Wi-Fi & MQTT di `auditor/IoTSecurityAuditor/auditor_config.h` dan
`target/SmartNodeTarget/target_config.h`.

---

## 3. Testing and Evaluation

### Skenario Fungsional
1. **Target Mode Rentan** → jalankan audit (tombol fisik / tombol Node-RED) → ke-6 celah
   terdeteksi, skor `0–20` (CRITICAL), LED merah berkedip, buzzer 3× cepat, laporan tampil
   di OLED & Dashboard.
2. **Target Mode Aman** (geser saklar) → audit ulang → celah tertutup, skor `90–100` (SECURE),
   LED hijau, Dashboard menampilkan PASS.
3. **Partial Hardening** (mis. `HARDEN WIFI` lewat Serial target, BLE tetap terbuka) → hanya
   `I6/I7` yang FAIL, tanpa *false positive* pada kategori lain.

### Uji FreeRTOS & Memori
- *Response time* ISR tombol saat sedang *network scan*.
- *Free heap* sebelum vs sesudah 10 siklus audit (bukti tanpa *memory leak*).
- Matikan ESP32 #2 di tengah audit → `xScanTimeoutTimer` mencegah *hang/deadlock*.

### Uji Daya (Modul 8)
Bandingkan perilaku **Active Scanning** vs **Idle Light Sleep**. *(Tanpa USB tester, konsumsi
arus memakai estimasi datasheet; lihat `docs/PENGUJIAN.md`.)*

Detail lengkap & tabel hasil: [`docs/PENGUJIAN.md`](docs/PENGUJIAN.md).

---

## 4. Conclusion

IoT Security Auditore membuktikan bahwa audit awal OWASP IoT Top 10 dapat dilakukan oleh perangkat
*embedded* portabel berbiaya rendah. Dengan FreeRTOS dual-core, enam kategori kerentanan diperiksa
secara paralel dan aman, lalu diubah menjadi *Security Score* yang mudah dipahami. Perbandingan
Mode Rentan vs Mode Aman memperlihatkan secara konkret pentingnya *hardening* perangkat IoT:
kredensial kuat, penutupan layanan tak perlu, enkripsi data, proteksi privasi BLE, dan konfigurasi
default yang aman.

---

## 5. References
1. OWASP Foundation, "OWASP Internet of Things Top 10," 2018.
2. Espressif Systems, "ESP32 Technical Reference Manual," 2023.
3. FreeRTOS, "The FreeRTOS Reference Manual," Amazon Web Services, 2022.
4. Modul Praktikum Internet of Things 2026, Departemen Teknik Elektro, Universitas Indonesia.
5. Bluetooth SIG, "Bluetooth Core Specification," 2021.
6. R. A. Light, "Mosquitto: server and client implementation of the MQTT protocol," *JOSS*, 2017.
