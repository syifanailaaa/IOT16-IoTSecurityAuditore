# Node-RED SOC Dashboard — IoT Security Auditore (Kelompok 16)

Dashboard mini-SOC: menampilkan skor keamanan, matriks OWASP, tabel rekomendasi,
grafik tren, dan tombol kendali jarak jauh (MQTT dua arah). Penanggung jawab: **zhafarrel**.

## Prasyarat
- Node.js + Node-RED terpasang (lihat Modul 9 pada modul praktikum).
- Palette **Dashboard 2.0**: `@flowfuse/node-red-dashboard`.

## 1. Pasang palette Dashboard 2.0
Node-RED → menu ☰ → **Manage palette** → tab **Install** → cari
`@flowfuse/node-red-dashboard` → **Install**.
(Ini dashboard generasi baru, berbeda dari `node-red-dashboard` lama.)

## 2. Impor flow
Menu ☰ → **Import** → **select a file to import** → pilih `flows.json` → **Import** → **Deploy**.

## 3. Konfigurasi broker
Flow memakai broker default `broker.hivemq.com:1883`. Jika memakai Mosquitto lokal,
buka salah satu node MQTT → edit node `Broker IoT16` → ganti Server ke IP laptop →
Deploy. Lihat `mosquitto/README.md`.

## 4. Buka dashboard
Klik ikon Dashboard 2.0 di sidebar (pojok kanan atas) → **open dashboard**,
atau buka `http://localhost:1880/dashboard/audit`.

## Topik MQTT
| Arah | Topik | Isi |
| :-- | :-- | :-- |
| ESP32#1 → NR | `iot16/auditore/report` | Laporan audit (skor + findings) |
| ESP32#1 → NR | `iot16/auditore/status` | Fase, mode, mute |
| ESP32#2 → NR | `iot16/smartnode/state`  | Mode & status target |
| ESP32#1 → NR | `iot16/auditore/discovery` | Daftar perangkat hasil Discovery pasif |
| ESP32#1 → NR | `iot16/auditore/whitelist` | Daftar IP yang diizinkan diaudit |
| NR → ESP32#1 | `iot16/auditore/command`| `START_FULL_AUDIT` / `START_BLE_ONLY` / `MUTE_BUZZER` / `RESET_STATUS` / `DISCOVER` / `ADD_TARGET` / `REMOVE_TARGET` / `CLEAR_TARGETS` |

Laporan berlabel `risk_level = "TAK TERJANGKAU"` berarti target offline saat audit
(*reachability guard*), bukan hasil aman.

## Isi Dashboard
1. **Remote Control** — 4 tombol perintah ke Auditor.
2. **Security Score** — gauge 0–100 (merah/kuning/hijau).
3. **OWASP Matrix** — 6 kartu PASS/FAIL/SKIP (I1,I2,I3,I6,I7,I9).
4. **Remediation** — tabel temuan FAIL + rekomendasi perbaikan.
5. **Trend** — grafik skor (Before vs After Hardening).
6. **Status** — fase auditor & status target.
7. **Discovery & Daftar Izin Audit** — tombol Scan Perangkat, tabel hasil, tombol Izinkan/Cabut.

> Bila sebelumnya sudah mengimpor flow versi lama, **hapus dulu** tab lama beserta node konfigurasi
> dashboard-nya (menu ☰ → Configuration nodes), lalu impor ulang `flows.json` dan Deploy.
> Laporan berlabel `TIDAK LENGKAP` / `TAK TERJANGKAU` tidak diplot ke grafik Trend.
>
> Bila dashboard menampilkan *"We currently do not support multiple ui-base nodes"*, Node-RED
> sudah punya `ui-base` dari flow lain (mis. flow Modul 9). Buka ☰ → Configuration nodes →
> hapus `ui-base` "Auditore SOC", lalu set field *UI* pada page "Security Audit" ke `ui-base`
> yang tersisa → Deploy.

## Tips Demo
- Jalankan audit saat target **Mode Rentan** → skor rendah (CRITICAL), lalu geser
  saklar target ke **Mode Aman** dan audit lagi → skor naik. Grafik Trend menampilkan
  kedua titik untuk membuktikan efektivitas hardening.
