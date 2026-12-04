# Setup, Build & Upload

Dua ESP32 memakai core **arduino-esp32 2.0.17** dan partisi **Huge APP (3MB No OTA)**.

## 0. Konfigurasi wajib sebelum upload
Isi SSID/password hotspot (dan broker bila pakai Mosquitto) di **kedua** file:
- `auditor/IoTSecurityAuditor/auditor_config.h`
- `target/SmartNodeTarget/target_config.h`

```c
#define WIFI_SSID  "nama_hotspot"
#define WIFI_PASS  "password_hotspot"
```
Kedua ESP32 dan laptop harus berada di **hotspot yang sama**.

## Opsi A — PlatformIO (VS Code)
1. Install extension **PlatformIO IDE**.
2. **File → Open Folder** → pilih folder `auditor/` (untuk ESP32 #1) atau `target/` (ESP32 #2).
   Setiap folder punya `platformio.ini` sendiri.
3. Colok ESP32, klik **Upload** (ikon panah). Library terunduh otomatis dari `lib_deps`.
4. Buka **Serial Monitor** (115200).

> Upload satu per satu: colok satu ESP32, upload folder yang sesuai, lalu ganti.

## Opsi B — Arduino IDE
1. **Boards Manager** → pasang **esp32 by Espressif** (gunakan 2.0.x).
2. **Library Manager** → pasang: `ArduinoJson` (v7), `PubSubClient`, `Adafruit SSD1306`,
   `Adafruit GFX Library`.
3. Buka sketch:
   - ESP32 #1: `auditor/IoTSecurityAuditor/IoTSecurityAuditor.ino`
   - ESP32 #2: `target/SmartNodeTarget/SmartNodeTarget.ino`
   Semua file `.cpp/.h` di folder sketch ikut ter-compile otomatis.
4. **Tools:** Board = **ESP32 Dev Module** (board *DOIT ESP32 DEVKIT V1* tidak punya menu partisi),
   **Partition Scheme = Huge APP (3MB No OTA/1MB SPIFFS)**,
   Port = COM ESP32. Lalu **Upload**.

> ⚠️ Jika Partition Scheme masih *Default*, upload gagal karena firmware > 1.2MB.
> Wajib pilih **Huge APP**.

## Verifikasi cepat
- **Target:** Serial menampilkan mode (VULNERABLE/HARDENED), IP, dan status layanan.
  Ketik `HELP` di Serial Monitor untuk daftar perintah.
- **Auditor:** Serial menampilkan IP dan "Siap. Tekan tombol START". Tekan START → audit jalan.

## Perintah Serial di Target (ESP32 #2)
| Perintah | Fungsi |
| :-- | :-- |
| `STATUS` | Tampilkan mode & status tiap proteksi |
| `HARDEN <NAMA\|ALL>` | Aktifkan proteksi (restart) |
| `VULN <NAMA\|ALL>` | Nonaktifkan proteksi (restart) |
| `TOKEN` | Tampilkan token API saat ini |
| `HELP` | Bantuan |

`NAMA`: `WIFI PORT AUTH API PRIV BLE MQTT TAMPER`. Saklar fisik = master Rentan/Aman;
perintah Serial dipakai untuk skenario *partial hardening*.
