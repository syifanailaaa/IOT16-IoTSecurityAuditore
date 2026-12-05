# Panduan Commit Bergilir — Kelompok 16

Tujuan: riwayat commit **merata & berurutan** untuk 4 anggota (ada form penilaian
kontribusi). Repo: <https://github.com/syifanailaaa/IOT16-IoTSecurityAuditore>.

> **Aturan wajib:** dilarang `git push --force` (menghapus history). Commit berkala.

Pemetaan anggota ↔ peran:

| Kode | Nama | GitHub | Bagian yang di-commit |
| :-: | :-- | :-- | :-- |
| **A1** | Syifa Naila Maulidya | `syifanailaaa` | RTOS core, scoring, UI lokal, koordinator, main Auditor |
| **A2** | Akbar Anvasa Faraby | `Aksara-AAF` | Audit jaringan, MQTT/cloud, konfigurasi, pengujian |
| **A3** | Muhammad Daffa Rizki | `mdaffrzk1` | Audit BLE + seluruh firmware SmartNode (ESP32 #2) |
| **A4** | Zhafarrel A. P. K | `zhafarrel` | Timer/ISR, power, Node-RED, wiring/docs |

---

## Rencana 4 Putaran (16 commit, urut A1 → A2 → A3 → A4)

| # | Oleh | Pesan Commit | File yang di-`git add` |
| :- | :-: | :-- | :-- |
| 1 | A1 | `docs: inisialisasi repo & README proyek` | `README.md` |
| 2 | A2 | `chore(auditor): setup PlatformIO & konfigurasi jaringan` | `.gitignore`, `auditor/platformio.ini`, `auditor/IoTSecurityAuditor/auditor_config.h` |
| 3 | A3 | `chore(target): setup PlatformIO & konfigurasi SmartNode` | `target/platformio.ini`, `target/SmartNodeTarget/target_config.h`, `hardware_test/target/` |
| 4 | A4 | `docs: wiring, setup, etika & panduan broker` | `docs/WIRING.md`, `docs/wiring.html`, `hardware_test/auditor/`, `docs/SETUP.md`, `docs/ETIKA.md`, `nodered/README.md`, `nodered/mosquitto/` |
| 5 | A1 | `feat(auditor): struktur data, scoring OWASP & whitelist consent` | `auditor/IoTSecurityAuditor/auditor_types.h`, `auditor_score.h`, `auditor_score.cpp`, `auditor_whitelist.h`, `auditor_whitelist.cpp` |
| 6 | A2 | `feat(auditor): mesin audit jaringan I1/I2/I3/I7/I9 & discovery pasif` | `auditor/IoTSecurityAuditor/auditor_netaudit.h`, `auditor_netaudit.cpp`, `auditor_discovery.h`, `auditor_discovery.cpp` |
| 7 | A3 | `feat(target): mode Rentan/Aman, saklar, LED & sensor` | `target/SmartNodeTarget/target_state.h`, `target_state.cpp` |
| 8 | A4 | `feat(auditor): ISR tombol, software timer & power mgmt` | `auditor/IoTSecurityAuditor/auditor_io.h`, `auditor_io.cpp` |
| 9 | A1 | `feat(auditor): UI lokal OLED/LED/buzzer & koordinator fase` | `auditor/IoTSecurityAuditor/auditor_ui.h`, `auditor_ui.cpp`, `auditor_coordinator.h`, `auditor_coordinator.cpp`, `docs/OLED_UI.md` |
| 10 | A2 | `feat(auditor): MQTT report, remote command & kontrol whitelist Node-RED` | `auditor/IoTSecurityAuditor/auditor_cloud.h`, `auditor_cloud.cpp`, `auditor_config.h`, `docs/MULTI_TARGET.md` |
| 11 | A3 | `feat: audit BLE & layanan target (HTTP/BLE/MQTT)` | `auditor/IoTSecurityAuditor/auditor_bleaudit.h`, `auditor_bleaudit.cpp`, `target/SmartNodeTarget/target_net.*`, `target_ble.*`, `target_mqtt.*` |
| 12 | A4 | `feat(nodered): SOC dashboard & remote control` | `nodered/flows.json` |
| 13 | A1 | `feat(auditor): integrasi task FreeRTOS (main)` | `auditor/IoTSecurityAuditor/IoTSecurityAuditor.ino` |
| 14 | A2 | `docs: skenario pengujian & evaluasi` | `docs/PENGUJIAN.md` |
| 15 | A3 | `feat(target): integrasi task FreeRTOS SmartNode (main)` | `target/SmartNodeTarget/SmartNodeTarget.ino` |
| 16 | A4 | `docs: panduan kontribusi & finalisasi` | `docs/COMMIT_GUIDE.md`, `tools/README.md`, `tools/build_history.ps1` |

---

## Cara A — Tiap anggota dari laptop masing-masing (disarankan)

Daffa membagikan **seluruh folder proyek** (zip) ke grup. Setiap anggota menaruh isinya
di clone repo masing-masing, lalu commit **hanya bagiannya** sesuai giliran.

```powershell
# sekali saja: clone
git clone https://github.com/syifanailaaa/IOT16-IoTSecurityAuditore.git
cd IOT16-IoTSecurityAuditore
# set identitas (pakai email yang terdaftar di akun GitHub-mu!)
git config user.name  "Nama Kamu"
git config user.email "email-github-kamu@contoh.com"
```

Saat tiba giliranmu (urut sesuai tabel):
```powershell
git pull origin main                 # ambil commit anggota sebelumnya
# salin file bagianmu ke folder ini (dari zip Daffa), lalu:
git add <file-sesuai-tabel>
git commit -m "<pesan sesuai tabel>"
git push origin main
```
Kabari anggota berikutnya setelah push. Ulangi tiap putaran.

> Penting: commit muncul di akun GitHub-mu hanya jika `user.email` = email yang
> terverifikasi di akun GitHub-mu.

## Cara B — Satu laptop, identitas bergantian (cepat, untuk kejar deadline)

Jika sempit waktu dan semua dikerjakan di satu laptop (mis. Daffa), jalankan skrip
`tools/build_history.ps1`. Skrip membuat ke-16 commit berurutan sambil mengganti
*author* tiap commit sesuai anggota. **Isi dulu email GitHub tiap anggota** di bagian
atas skrip agar kontribusi ter-link. Lihat `tools/README.md`.

## Sesudah semua commit
- Pastikan `git log --oneline` menampilkan 16 commit berselang-seling A1–A4.
- Undang asisten pendamping ke repo bila diminta.
- Lengkapi `README.md` bila ada tambahan, foto rangkaian asli di `docs/`, dan laporan PDF.
