# Pernyataan Etika & Keamanan (Ethical Compliance)

**IoT Security Auditore** dibuat **khusus untuk tujuan defensive security auditing dan edukasi**
dalam rangka Proyek Akhir Praktikum IoT 2026 Kelompok 16.

## Prinsip
1. **Hanya testbed sendiri.** Seluruh pemindaian aktif (port probe, credential check,
   HTTP/BLE audit) **hanya diarahkan ke ESP32 #2 milik kelompok** yang lolos *whitelist*
   di firmware (`auditor_netaudit.cpp` → `whitelistAllowsIp()` dan filter nama/SSID/UUID target).
2. **Tidak menyentuh pihak lain.** Alat menolak memindai IP, SSID, atau perangkat BLE yang
   bukan milik testbed. Jaringan kampus dan perangkat publik tidak dipindai.
3. **Tidak merusak.** Pemeriksaan bersifat *non-destruktif*: TCP connect singkat lalu ditutup,
   pembacaan endpoint, dan daftar pendek kredensial bawaan — bukan brute-force, DoS, atau eksploitasi.
4. **Transparan.** Semua temuan dicetak ke Serial dan Dashboard; tidak ada data yang
   dikumpulkan diam-diam atau dikirim ke luar jaringan lab.

## Batasan Penggunaan
Dilarang menggunakan alat ini untuk memindai perangkat atau jaringan tanpa izin pemiliknya.
Penggunaan di luar testbed kelompok berada di luar tujuan proyek dan menjadi tanggung jawab pengguna.

## Kredensial & Data Uji
Kredensial (`admin:admin`, dll.), identitas "pemilik" (Budi Santoso), dan kunci pada firmware
adalah **data contoh fiktif** untuk simulasi kerentanan, bukan data asli siapa pun.
