# Auditor Multi-Target dengan Whitelist (Consent)

Semula Auditore hanya menilai satu target tetap (SmartNode). Versi ini
membuatnya bisa **menemukan banyak perangkat IoT di sekitar** lalu
**mengaudit hanya perangkat yang diizinkan operator**. Izin diberikan
manual dari dashboard Node-RED — inilah bukti *consent* (persetujuan).

> ETIKA: audit aktif (port scan, uji kredensial, baca API/GATT) berpotensi
> melanggar hukum bila dikenakan ke perangkat milik orang lain. Karena itu
> audit aktif **dikunci** pada daftar whitelist. Discovery hanya membaca
> sinyal yang memang dipancarkan perangkat (pasif) dan boleh dilakukan.
> Lihat [ETIKA.md](ETIKA.md).

## Dua tahap: Discovery lalu Audit

```
[1] DISCOVERY (pasif)            [2] OPERATOR MEMILIH          [3] AUDIT (aktif)
  WiFi scan  ─┐                    Node-RED menampilkan tabel     hanya untuk IP
  BLE adv    ─┼─> daftar  ──MQTT──> perangkat + tombol "Izinkan"  di whitelist
  mDNS LAN   ─┘   perangkat         operator klik perangkat        (port/HTTP/
                                    milik sendiri  ──MQTT cmd──>    MQTT/BLE)
```

### 1. Discovery (pemindaian pasif)
- Dipicu tombol **"Scan Perangkat (pasif)"** di Node-RED (`DISCOVER`) atau otomatis.
- Sumber data, semuanya hanya membaca siaran perangkat:
  - **Wi-Fi** — daftar SSID di sekitar + RSSI + apakah OPEN.
  - **BLE** — perangkat yang beriklan (nama + RSSI).
  - **mDNS** — perangkat di LAN yang mengiklankan layanan (http/arduino/mqtt), lengkap dengan IP.
- Hasil dikirim ke topik `iot16/auditore/discovery` dan tampil sebagai tabel di dashboard dan di OLED.
- Penanda: `*` = perangkat kelompok (SmartNode), `!` = Wi-Fi OPEN / nama bawaan pabrik.

### 2. Operator memilih (consent)
- Tabel Node-RED punya tombol **Izinkan** / **Cabut** per baris.
- Hanya perangkat yang punya **IP** (dari mDNS atau input manual) yang bisa diizinkan — audit aktif butuh IP.
- Klik Izinkan → kirim `{"cmd":"ADD_TARGET","ip":"192.168.1.57"}`.
- Daftar izin disimpan di **NVS (flash)** Auditor, jadi tidak hilang saat restart (maksimum 8 perangkat).

### 3. Audit aktif
- Saat tombol START (atau perintah Node-RED) menjalankan audit, Auditor hanya menyentuh IP yang ada di whitelist (`whitelistAllowsIp()` → `wlAllows()`).
- Pilih target aktif berikutnya dengan `{"cmd":"SET_TARGET","ip":"..."}` (harus sudah diizinkan).
- Perangkat di luar whitelist tetap hanya terlihat di daftar, tidak pernah disentuh.

## Pemeriksaan generik (perangkat non-SmartNode)
Agar berguna untuk IoT lain, cek dibuat tidak bergantung pada firmware SmartNode:

| Kode | Cek generik |
| :-- | :-- |
| I1 | Root HTTP yang meminta auth (401) lalu **menerima** kredensial bawaan pabrik → login lemah. Pola SmartNode `/login` tetap dikenali. |
| I2 | TCP connect ke port umum (23/80/1883/8080/8266); Telnet/debug terbuka → tidak aman. |
| I3 | GET tanpa token ke `/`, `/config`, `/status`, `/api`, `/info`; bila membocorkan kata sensitif (pass/ssid/token/secret/apikey) → FAIL. |
| I6 | BLE Public MAC / identitas pemilik bocor di iklan. |
| I7 | MQTT sensor terbaca plaintext; GATT BLE bisa dibaca tanpa pairing. |
| I9 | AP target OPEN / SSID berpola bawaan pabrik. |

Perangkat yang tidak melayani HTTP otomatis mendapat PASS untuk I1/I3 (tidak ada yang bisa diuji), bukan FAIL palsu.

## Topik MQTT baru
| Topik | Arah | Isi |
| :-- | :-- | :-- |
| `iot16/auditore/discovery` | pub | `{count, devices:[{src,name,ip,rssi,flag,known,allowed}]}` |
| `iot16/auditore/whitelist` | pub (retained) | array IP yang diizinkan, mis. `["192.168.1.57"]` |
| `iot16/auditore/command` | sub | perintah lama + `DISCOVER`, `{"cmd":"ADD_TARGET","ip":".."}`, `REMOVE_TARGET`, `CLEAR_TARGETS`, `SET_TARGET` |

## Batasan jujur
- Discovery LAN lewat mDNS hanya menemukan perangkat yang **mengiklankan** layanan mDNS; tidak semua IoT melakukannya. IP lain bisa ditambah manual.
- Cek generik berbasis heuristik, jadi hasil pada perangkat asing bisa `SKIP` atau kurang presisi dibanding pada SmartNode. Skor paling bermakna untuk demo SmartNode Rentan vs Aman.
- Tetap hanya untuk perangkat milik/di bawah izin kelompok. Alat ini defensif-edukatif, bukan pemindai massal.
