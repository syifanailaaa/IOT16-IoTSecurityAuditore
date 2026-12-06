# Rancangan Tampilan OLED — IoT Security Auditore (ESP32 #1)

Implementasi: `auditor/IoTSecurityAuditor/auditor_ui.cpp` (task `taskLocalUI`, Core 1, prioritas 1).
Layar: OLED SSD1306 I2C 0.96" 128×64, alamat `0x3C`, SDA GPIO21, SCL GPIO22 (lihat `docs/WIRING.md`).

## 1. Zona layar
Font `setTextSize(1)` = 6×8 piksel → 21 karakter × 8 baris.

| Zona | Koordinat | Isi |
| :-- | :-- | :-- |
| Header | y = 0..15, garis di y = 15 | Judul layar / skor + level risiko / status koneksi |
| Body | y = 18..53 | Target, progress bar, matriks OWASP, detail temuan |
| Footer | y = 56..63 | Petunjuk tombol `[B1]` (START, GPIO4) dan `[B2]` (MODE, GPIO23) |

Pembagian ini pas untuk OLED dua warna (16 piksel atas kuning, sisanya biru), dan tetap rapi di OLED satu warna.

## 2. Alur layar

```mermaid
stateDiagram-v2
    [*] --> STANDBY : boot
    STANDBY --> SCANNING : B1 / perintah Node-RED
    SCANNING --> SUMMARY : audit selesai
    SCANNING --> TIMEOUT : xScanTimeoutTimer per fase (40/20 dtk) / target offline / audit tidak lengkap (reachability guard)
    SCANNING --> CANCELLED : B1 ditekan saat audit
    CANCELLED --> STANDBY : otomatis 1,5 dtk
    TIMEOUT --> SUMMARY : otomatis 4 dtk / B2 (hasil parsial)
    SUMMARY --> DETAIL : B2 (jika ada FAIL)
    SUMMARY --> STANDBY : B2 (jika semua PASS)
    DETAIL --> DETAIL : B2 (FAIL berikutnya)
    DETAIL --> STANDBY : B2 setelah FAIL terakhir
    DETAIL --> SUMMARY : tanpa tombol 10 dtk
    SUMMARY --> SCANNING : B1 (audit ulang)
    STANDBY --> SLEEP : xIdleSleepTimer 60 dtk
    SLEEP --> STANDBY : B1 (ext0 wakeup)
```

## 3. Tampilan per layar

```text
STANDBY                 SCANNING                SUMMARY (Mode Rentan)
+---------------------+ +---------------------+ +---------------------+
|AUDITORE      MQTT:OK| |AUDIT BERJALAN...    | |SKOR   0/100 CRITICAL|
+---------------------+ +---------------------+ +---------------------+
|Tgt : 192.168.1.50   | |Step 2/3: HTTP & MQTT| |I1:FAIL     I6:FAIL  |
|Mode: FULL AUDIT     | |[########-----]  58% | |I2:FAIL     I7:FAIL  |
|Last: --/100     MUTE| |Temuan FAIL: 3       | |I3:FAIL     I9:FAIL  |
|                     | |                     | |Waktu 9.4 s          |
|[B1]Scan  [B2]Mode   | |[B1]Batal  [B2]Mute  | |MQTT:Sent [B2]Detail |
+---------------------+ +---------------------+ +---------------------+

DETAIL                  TIMEOUT                 SLEEP (2 dtk lalu panel OFF)
+---------------------+ +---------------------+ +---------------------+
|DETAIL FAIL 1/6      | |SCAN TIMEOUT!        | |MODE HEMAT DAYA      |
+---------------------+ +---------------------+ +---------------------+
|I1 Weak Password     | |Target tak merespons | |Masuk Light Sleep    |
|Login bawaan admin:ad| |Cek daya ESP32 #2    | |                     |
|min diterima         | |atau jarak WiFi/BLE. | |Tekan [B1] untuk     |
|Penalti: -20 poin    | |                     | |membangunkan...      |
|[B2]Lanjut [B1]Scan  | |[B1]Ulangi [B2]Hasil | |                     |
+---------------------+ +---------------------+ +---------------------+
```

- Header STANDBY kanan: `WiFi:OFF` bila Wi-Fi putus, selain itu `MQTT:OK` / `MQTT:OFF`.
- Kategori yang tidak diuji (mis. Mode BLE-only) tampil `SKIP`, bukan FAIL.
- Footer SUMMARY: `MQTT:Sent` setelah laporan benar-benar terkirim, `MQTT:...` saat menunggu, `MQTT:OFF` bila broker putus.
- Progress: Wi-Fi 8%, Port 20%, HTTP 40%, MQTT 58%, BLE 70→92% (bertambah selama scan BLE), skor 97%.

## 4. Fungsi tombol

| Layar | B1 START (GPIO4, ISR + wakeup) | B2 MODE (GPIO23) tekan singkat |
| :-- | :-- | :-- |
| STANDBY | Mulai audit | Ganti mode FULL ↔ BLE ONLY |
| SCANNING | **Batalkan audit** | Mute / unmute buzzer |
| SUMMARY | Audit ulang | Ke DETAIL (ada FAIL) / ke STANDBY |
| DETAIL | Audit ulang | FAIL berikutnya; setelah terakhir ke STANDBY |
| TIMEOUT | Audit ulang | Lihat hasil parsial |
| SLEEP | Bangunkan ESP32 | — |

Tekan **lama** B2 (≥ 1 dtk) di layar mana pun = mute/unmute buzzer.

## 5. LED & buzzer

| Skor | Label | LED | Buzzer |
| :-: | :-: | :-- | :-- |
| 80–100 | SECURE | Hijau (GPIO19) | 1× 150 ms |
| 50–79 | WARNING | Kuning (GPIO18) | 2× 200 ms |
| 0–49 | CRITICAL | Merah (GPIO17) berkedip | 3× 120 ms |
| — | audit berjalan | Kuning berkedip | — |

## 6. Catatan implementasi
- **Dirty flag:** layar hanya digambar ulang bila sidik jari isinya berubah, jadi tidak berkedip dan I2C tidak sibuk.
- **Thread-safe:** data laporan disalin lewat `reportSnapshot()` (pakai `xReportMutex`); akses OLED dijaga `xOledMutex` karena layar sleep digambar dari task tombol.
- **Batal audit:** ISR START menyetel `g_cancelRequested` saat audit berjalan; pekerja berhenti di pemeriksaan berikutnya, koordinator kembali ke `PH_IDLE` tanpa skor/buzzer.
- **MQTT satu pintu:** laporan hanya dikirim oleh `taskCloudPublisher` (PubSubClient tidak thread-safe); hasilnya dicatat di `g_reportSent` untuk footer.
