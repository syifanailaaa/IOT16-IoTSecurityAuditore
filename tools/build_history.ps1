# =====================================================================
#  build_history.ps1 — Buat 16 commit bergilir (A1->A2->A3->A4) x4 putaran
#  CARA B (satu laptop). Jalankan dari ROOT repo (folder berisi README.md).
#
#  PRASYARAT:
#   - Semua file proyek sudah ada di folder ini (belum di-commit).
#   - Isi EMAIL GitHub tiap anggota di bawah (pakai email terverifikasi di
#     akun GitHub masing-masing agar kontribusi ter-link ke akunnya).
#
#  Jalankan:  powershell -ExecutionPolicy Bypass -File tools\build_history.ps1
# =====================================================================

# ---------------- ISI EMAIL GITHUB TIAP ANGGOTA DI SINI ----------------
$Members = @{
  A1 = @{ Name = "Syifa Naila Maulidya";               Email = "syifanailamaulidya@gmail.com" }
  A2 = @{ Name = "Akbar Anvasa Faraby";                Email = "akbaranvasafaraby@gmail.com" }
  A3 = @{ Name = "Muhammad Daffa Rizki";               Email = "mdaffar105@gmail.com" }
  A4 = @{ Name = "Zhafarrel Alvarezqi Pradsandhanna K"; Email = "zhafarrelkadarusman812@gmail.com" }
}

# ---------------- Definisi 16 commit (urut) ----------------
$A = "auditor/IoTSecurityAuditor"
$T = "target/SmartNodeTarget"
$Commits = @(
  @{ By="A1"; Msg="docs: inisialisasi repo & README proyek"; Files=@("README.md") },
  @{ By="A2"; Msg="chore(auditor): setup PlatformIO & konfigurasi jaringan"; Files=@(".gitignore","auditor/platformio.ini","$A/auditor_config.h") },
  @{ By="A3"; Msg="chore(target): setup PlatformIO & konfigurasi SmartNode"; Files=@("target/platformio.ini","$T/target_config.h","hardware_test/target/platformio.ini","hardware_test/target/TargetHwTest/TargetHwTest.ino") },
  @{ By="A4"; Msg="docs: wiring, setup, etika & panduan broker"; Files=@("docs/WIRING.md","docs/wiring.html","hardware_test/auditor/platformio.ini","hardware_test/auditor/AuditorHwTest/AuditorHwTest.ino","docs/SETUP.md","docs/ETIKA.md","nodered/README.md","nodered/mosquitto/mosquitto.conf","nodered/mosquitto/README.md") },

  @{ By="A1"; Msg="feat(auditor): struktur data, scoring OWASP & whitelist consent"; Files=@("$A/auditor_types.h","$A/auditor_score.h","$A/auditor_score.cpp","$A/auditor_whitelist.h","$A/auditor_whitelist.cpp") },
  @{ By="A2"; Msg="feat(auditor): mesin audit jaringan I1/I2/I3/I7/I9 & discovery pasif"; Files=@("$A/auditor_netaudit.h","$A/auditor_netaudit.cpp","$A/auditor_discovery.h","$A/auditor_discovery.cpp") },
  @{ By="A3"; Msg="feat(target): mode Rentan/Aman, saklar, LED & sensor"; Files=@("$T/target_state.h","$T/target_state.cpp") },
  @{ By="A4"; Msg="feat(auditor): ISR tombol, software timer & power mgmt"; Files=@("$A/auditor_io.h","$A/auditor_io.cpp") },

  @{ By="A1"; Msg="feat(auditor): UI lokal OLED/LED/buzzer & koordinator fase"; Files=@("$A/auditor_ui.h","$A/auditor_ui.cpp","$A/auditor_coordinator.h","$A/auditor_coordinator.cpp","docs/OLED_UI.md") },
  @{ By="A2"; Msg="feat(auditor): MQTT report, remote command & kontrol whitelist Node-RED"; Files=@("$A/auditor_cloud.h","$A/auditor_cloud.cpp","$A/auditor_config.h","docs/MULTI_TARGET.md") },
  @{ By="A3"; Msg="feat: audit BLE & layanan target (HTTP/BLE/MQTT)"; Files=@("$A/auditor_bleaudit.h","$A/auditor_bleaudit.cpp","$T/target_net.h","$T/target_net.cpp","$T/target_ble.h","$T/target_ble.cpp","$T/target_mqtt.h","$T/target_mqtt.cpp") },
  @{ By="A4"; Msg="feat(nodered): SOC dashboard & remote control"; Files=@("nodered/flows.json") },

  @{ By="A1"; Msg="feat(auditor): integrasi task FreeRTOS (main)"; Files=@("$A/IoTSecurityAuditor.ino") },
  @{ By="A2"; Msg="docs: skenario pengujian & evaluasi"; Files=@("docs/PENGUJIAN.md") },
  @{ By="A3"; Msg="feat(target): integrasi task FreeRTOS SmartNode (main)"; Files=@("$T/SmartNodeTarget.ino") },
  @{ By="A4"; Msg="docs: panduan kontribusi & finalisasi"; Files=@("docs/COMMIT_GUIDE.md","tools/README.md","tools/build_history.ps1") }
)

# ---------------- Validasi ----------------
if (-not (Test-Path ".git")) { Write-Error "Jalankan dari ROOT repo (folder .git tidak ditemukan)."; exit 1 }
foreach ($k in $Members.Keys) {
  if ($Members[$k].Email -like "GANTI-*") {
    Write-Warning "Email $k ($($Members[$k].Name)) belum diisi -> commit $k tidak akan ter-link ke akun GitHub."
  }
}

# ---------------- Eksekusi ----------------
$i = 0
foreach ($c in $Commits) {
  $i++
  $m = $Members[$c.By]
  git config user.name  $m.Name  | Out-Null
  git config user.email $m.Email | Out-Null
  foreach ($f in $c.Files) {
    if (Test-Path $f) { git add -- $f | Out-Null }
    else { Write-Warning "[$i] File hilang, dilewati: $f" }
  }
  $author = "{0} <{1}>" -f $m.Name, $m.Email
  git commit --author=$author -m $c.Msg | Out-Null
  if ($LASTEXITCODE -eq 0) { Write-Host ("[{0,2}] {1,-3} {2}" -f $i, $c.By, $c.Msg) -ForegroundColor Green }
  else { Write-Warning "[$i] commit gagal / tidak ada perubahan: $($c.Msg)" }
}

Write-Host ""
Write-Host "Selesai. Cek: git log --oneline --format='%h %an  %s'" -ForegroundColor Cyan
Write-Host "Lalu push: git push origin main" -ForegroundColor Cyan
