# Skenario Pengujian & Evaluasi

Isi tabel "Hasil" saat demo nyata. Angka di bawah adalah ekspektasi desain.

## A. Uji Fungsional Deteksi

### Skenario 1 — Target Mode Rentan
Saklar target di posisi **Rentan**. Jalankan Full Audit (tombol START atau Node-RED).

| Kategori | Ekspektasi | Hasil |
| :-- | :-- | :-- |
| I1 Weak Password | FAIL (login `admin:admin` diterima) | |
| I2 Insecure Services | FAIL (port 23/8080 terbuka) | |
| I3 Insecure API | FAIL (`/config` bocor tanpa token) | |
| I6 Privacy | FAIL (BLE Public MAC + identitas bocor) | |
| I7 Insecure Transfer | FAIL (MQTT plaintext / GATT terbuka) | |
| I9 Insecure Default | FAIL (SoftAP OPEN + SSID default) | |
| **Skor** | **0–20 (CRITICAL)**, LED merah, buzzer 3× | |

### Skenario 2 — Target Mode Aman
Geser saklar ke **Aman**, tunggu target restart, audit ulang.

| Kategori | Ekspektasi | Hasil |
| :-- | :-- | :-- |
| I1–I9 | Semua PASS | |
| **Skor** | **90–100 (SECURE)**, LED hijau, buzzer 1× | |

### Skenario 3 — Partial Hardening
Target di Mode Rentan, lalu di Serial target ketik `HARDEN WIFI` lalu `HARDEN AUTH`
(BLE & lainnya tetap terbuka). Audit ulang.

| Ekspektasi | Hasil |
| :-- | :-- |
| I9 & I1 → PASS; I6/I7 tetap FAIL; tidak ada false positive | |
| Skor di rentang WARNING | |

## B. Uji Performa FreeRTOS & Memori

| Uji | Cara | Ekspektasi | Hasil |
| :-- | :-- | :-- | :-- |
| Responsivitas ISR | Tekan START saat scan berjalan | Ditanggapi < 50 ms | |
| Anti memory-leak | Catat `esp_get_free_heap_size()` sebelum & sesudah 10 audit | Selisih ≈ 0 (stabil) | |
| Anti-hang (timeout) | Matikan ESP32 #2 saat audit | Auditor timeout 15 s, tidak hang | |
| Stack high-water | `uxTaskGetStackHighWaterMark` tiap task | Sisa > 0 | |

> Auditor mencetak heap tiap 30 detik (`[SYS] ... Heap=...`). Catat untuk tabel.

## C. Uji Daya (Modul 8) — Estimasi (tanpa USB tester)
| Kondisi | Arus tipikal (datasheet ESP32) |
| :-- | :-- |
| Active scanning (Wi-Fi+BLE) | ~120–240 mA |
| Idle / Light Sleep | ~0.8–2 mA |

Auditor masuk Light Sleep setelah 60 detik idle dan bangun saat tombol START ditekan
(lihat log `[PWR]`). Untuk pengukuran riil, sisipkan USB ammeter bila tersedia.

## D. Checklist Demo Presentasi
- [ ] Kedua ESP32 menyala & terhubung hotspot.
- [ ] Node-RED Dashboard terbuka & broker tersambung.
- [ ] Skenario 1 (Rentan) → CRITICAL.
- [ ] Skenario 2 (Aman) → SECURE; grafik Trend menampilkan kedua skor.
- [ ] Remote control (Start/BLE/Mute/Reset) dari Dashboard berfungsi.
- [ ] Tamper SW-420: ketuk target di Mode Aman → alert muncul di Dashboard.
