# Panduan Wiring — IoT Security Auditore (Kelompok 16)

Versi visual (gambar breadboard + checklist): buka [`docs/wiring.html`](wiring.html) di browser.
Semua pin sesuai firmware (`auditor_config.h` dan `target_config.h`). Komponen sesuai BOM, tidak diubah.

## 0. Konsep: 1 ESP32 + komponennya di 1 breadboard

ESP32 DOIT 30-pin ditancap di **ujung kiri breadboard (baris 1–15)**, port USB menghadap keluar
(ke kiri), antena ke kanan. Karena board ESP32 lebar, hanya **satu sisi** pin yang menyisakan
1 lubang bebas per pin. Maka:

- **ESP32 #1** memakai pin di **baris kanan board** (sisi 3V3). Lubang bebasnya kolom **j**.
- **ESP32 #2** memakai pin di **baris kiri board** (sisi ADC1, wajib untuk LDR saat Wi-Fi aktif).
  Lubang bebasnya kolom **a**. Sisi ini tidak punya pin 3V3, jadi **GPIO13 dijadikan sumber 3,3V**
  untuk sensor (arus total < 10 mA, aman).

**Aturan anti-tabrakan kabel:**
1. Kabel **sinyal** semuanya keluar dari **satu sisi** breadboard; kabel **daya/GND komponen** di
   **sisi sebaliknya**. Jadi kedua kelompok kabel tidak pernah bertemu.
2. Urutan pin ESP32 = urutan komponen. Pin **terdekat** ke komponen dipasang ke komponen
   **terdekat**. Kabel membentuk lapisan bertingkat (pendek di dalam, panjang di luar), tidak bersilangan.
3. Pasang kabel sinyal **berurutan dari nomor 1** (paling pendek) ke nomor terakhir (paling panjang).

**Notasi:** `e12` = kolom **e**, baris **12**. Lubang a–e satu baris saling terhubung, f–j juga.
`A+`/`A−` = rail di sisi kolom a, `J+`/`J−` = rail di sisi kolom j. `A+:16` = lubang rail A+ di baris 16.
**Warna kabel:** merah = 3V3 · hitam = GND · kuning = input · hijau = output · biru = I2C.
**Kabel:** semua **M-M**. ESP32 #1 = 20, ESP32 #2 = 17, total 37 (stok 40). Kabel M-F tidak dipakai.

**Pinout DOIT 30-pin** (antena di atas, USB di bawah, tulisan menghadap kamu):

| Kiri (atas → bawah) | Kanan (atas → bawah) |
| :-- | :-- |
| EN, VP, VN, D34, D35, D32, D33, D25, D26, D27, D14, D12, D13, GND, VIN | D23, D22, TX0, RX0, D21, D19, D18, D5, TX2, RX2, D4, D2, D15, GND, 3V3 |

Setelah diputar (USB ke kiri, tulisan menghadap atas): baris **kiri** board berada di sisi
kolom **a**, baris **kanan** di sisi kolom **j**. Pin paling bawah (VIN / 3V3) ada di **baris 1**.

> ⚠️ **VIN = 5V. Jangan pernah dipakai.** Selalu cocokkan dengan label tercetak di board.
> Jika rail breadboard terputus di tengah (garis merah/biru terputus), sambung kedua potongan rail
> di **sisi daya** (ESP32 #1: rail A, ESP32 #2: rail J) dengan 1 jumper per rail.

## 1. ESP32 #1 — Auditor (zhafarrel: daya & tombol, syifanailaaa: OLED, LED, buzzer)

**ESP32:** baris kiri board di kolom **a**, baris kanan di kolom **i**, baris 1–15. Lubang bebas `j1`–`j15`:

| Lubang | j1 | j2 | j3 | j4 | j5 | j6 | j7 | j8 | j9 | j10 | j11 | j12 | j13 | j14 | j15 |
| :-- | :-: | :-: | :-: | :-: | :-: | :-: | :-: | :-: | :-: | :-: | :-: | :-: | :-: | :-: | :-: |
| Pin | 3V3 | GND | D15 | D2 | **D4** | **RX2** | **TX2** | D5 | **D18** | **D19** | **D21** | RX0 | TX0 | **D22** | **D23** |

Sisi sinyal = bawah (kolom j). Sisi daya komponen = atas (rail A).

### Penempatan komponen
| Komponen | Lubang | Catatan |
| :-- | :-- | :-- |
| Tombol MODE | `e18` `f18` `e20` `f20` | Menyeberangi celah tengah |
| OLED SSD1306 (tegak) | `c23` VCC · `c24` GND · `c25` SCL · `c26` SDA | Ditancap berdiri, layar menghadap samping |
| Resistor 220Ω + LED hijau | R `f29`–`d29` · LED + `c29`, − `c30` | Resistor menyeberangi celah |
| Resistor 220Ω + LED kuning | R `f33`–`d33` · LED + `c33`, − `c34` | |
| Resistor 220Ω + LED merah | R `f37`–`d37` · LED + `c37`, − `c38` | |
| Buzzer aktif polos | + `f41`, − `e41` | Kaki menyeberangi celah (jarak 0,3") |
| Tombol START | `e45` `f45` `e47` `f47` | Menyeberangi celah tengah |

### Kabel daya
| No | Dari | Ke | Warna | Fungsi |
| :-: | :-- | :-- | :-- | :-- |
| P1 | `j1` (3V3) | `J+:1` | merah | 3V3 ke rail J+ |
| P2 | `j2` (GND) | `J−:2` | hitam | GND ke rail J− |
| P3 | `J+:16` | `A+:16` | merah | jembatan rail + |
| P4 | `J−:17` | `A−:17` | hitam | jembatan rail − |

### Kabel sinyal (pasang urut 1 → 8, lewat sisi bawah)
| No | Dari | Ke | Pin | Warna | Fungsi |
| :-: | :-- | :-- | :-- | :-- | :-- |
| 1 | `j15` | `j20` | D23 | kuning | Tombol MODE |
| 2 | `j14` | `e25` | D22 | biru | OLED SCL |
| 3 | `j11` | `e26` | D21 | biru | OLED SDA |
| 4 | `j10` | `j29` | D19 | hijau | LED hijau |
| 5 | `j9` | `j33` | D18 | hijau | LED kuning |
| 6 | `j7` | `j37` | TX2 (GPIO17) | hijau | LED merah |
| 7 | `j6` | `j41` | RX2 (GPIO16) | hijau | Buzzer |
| 8 | `j5` | `j47` | D4 | kuning | Tombol START + wakeup |

### Jumper daya komponen (sisi atas)
| Dari | Ke | Warna | Fungsi |
| :-- | :-- | :-- | :-- |
| `a18` | `A−` | hitam | Tombol MODE (kaki diagonal `e18`↔`f20`) |
| `a23` | `A+` | merah | VCC OLED |
| `a24` | `A−` | hitam | GND OLED |
| `a30` · `a34` · `a38` | `A−` | hitam | Katoda 3 LED |
| `a41` | `A−` | hitam | Kaki − buzzer |
| `a45` | `A−` | hitam | Tombol START (kaki diagonal `e45`↔`f47`) |

Total: 4 kabel daya + 8 sinyal + 8 jumper = **20 M-M**. Catu daya: power bank ke USB ESP32 #1.

## 2. ESP32 #2 — SmartNode Target (mdaffrzk1)

**ESP32:** baris kiri board di kolom **b**, baris kanan di kolom **j**, baris 1–15. Lubang bebas `a1`–`a15`:

| Lubang | a1 | a2 | a3 | a4 | a5 | a6 | a7 | a8 | a9 | a10 | a11 | a12 | a13 | a14 | a15 |
| :-- | :-: | :-: | :-: | :-: | :-: | :-: | :-: | :-: | :-: | :-: | :-: | :-: | :-: | :-: | :-: |
| Pin | VIN ⚠️ | **GND** | **D13** | D12 | D14 | D27 | **D26** | **D25** | D33 | **D32** | **D35** | **D34** | VN | VP | EN |

Sisi sinyal = atas (kolom a). Sisi daya komponen = bawah (rail J). `a1` (VIN) dibiarkan kosong.

### Penempatan komponen
| Komponen | Lubang | Catatan |
| :-- | :-- | :-- |
| Slide switch SPDT | `c18` · `c19` (kaki tengah) · `c20` | `c20` tidak disambung |
| Resistor 10kΩ pull-up saklar | `e19`–`g19` | Menyeberangi celah |
| LDR polos | `e24`–`f24` | Menyeberangi celah, tanpa polaritas |
| Resistor 10kΩ divider LDR | `c24`–`c27` | |
| SW-420 (tegak) | `b31` VCC · `b32` GND · `b33` DO | Cocokkan urutan dengan label modul |
| Resistor 220Ω + LED merah | R `e37`–`g37` · LED + `h37`, − `h38` | Menyala di Mode Rentan |
| Resistor 220Ω + LED hijau | R `e42`–`g42` · LED + `h42`, − `h43` | Menyala di Mode Aman |

### Kabel daya
| No | Dari | Ke | Warna | Fungsi |
| :-: | :-- | :-- | :-- | :-- |
| P1 | `a2` (GND) | `A−:2` | hitam | GND ke rail A− |
| P2 | `a3` (D13) | `A+:3` | merah | Sumber 3,3V sensor (GPIO13 HIGH) |
| P3 | `A+:16` | `J+:16` | merah | jembatan rail + |
| P4 | `A−:17` | `J−:17` | hitam | jembatan rail − |

### Kabel sinyal (pasang urut 1 → 5, lewat sisi atas)
| No | Dari | Ke | Pin | Warna | Fungsi |
| :-: | :-- | :-- | :-- | :-- | :-- |
| 1 | `a12` | `a19` | D34 | kuning | Saklar mode (LOW = Rentan) |
| 2 | `a11` | `a24` | D35 | kuning | LDR (ADC1) |
| 3 | `a10` | `a33` | D32 | kuning | DO SW-420 |
| 4 | `a8` | `a37` | D25 | hijau | LED merah |
| 5 | `a7` | `a42` | D26 | hijau | LED hijau |

### Jumper daya komponen (sisi bawah)
| Dari | Ke | Warna | Fungsi |
| :-- | :-- | :-- | :-- |
| `e18` | `J−` | hitam | Kaki saklar ke GND |
| `j19` | `J+` | merah | Pull-up 10kΩ ke 3,3V |
| `j24` | `J+` | merah | LDR ke 3,3V |
| `e27` | `J−` | hitam | Resistor LDR ke GND |
| `e31` | `J+` | merah | VCC SW-420 |
| `e32` | `J−` | hitam | GND SW-420 |
| `j38` · `j43` | `J−` | hitam | Katoda 2 LED |

Total: 4 kabel daya + 5 sinyal + 8 jumper = **17 M-M**. Catu daya: USB laptop (sekaligus Serial Monitor).

## 3. Tes hardware (sebelum firmware utama)
- **ESP32 #1:** upload `hardware_test/auditor`. Serial Monitor (115200) harus menampilkan
  `[I2C] Perangkat di 0x3C` dan `[OLED] OK`. LED hijau → kuning → merah menyala bergantian,
  buzzer bunyi 2×. Tekan START → LED hijau + beep; tekan MODE → LED kuning + beep.
- **ESP32 #2:** upload `hardware_test/target`. LED merah lalu hijau menyala. Geser saklar →
  `RENTAN`/`AMAN` berganti dan LED ikut. Tutup LDR → nilai LDR turun. Ketuk SW-420 → `GETAR!`.
- Jika arah saklar terbalik, cukup pakai sisi sebaliknya sebagai posisi Rentan; kabel tidak perlu diubah.

## 4. Troubleshooting
| Gejala | Cek |
| :-- | :-- |
| `[I2C] TIDAK ADA perangkat` | Urutan pin OLED; kabel 2 (D22) ke `e25`, kabel 3 (D21) ke `e26`; `a23` ke A+, `a24` ke A− |
| Semua komponen ESP32 #1 mati | Jembatan rail `J+:16`↔`A+:16` dan `J−:17`↔`A−:17` |
| Semua sensor ESP32 #2 mati | Kabel `a3` (D13) ke `A+`; jembatan rail A↔J; firmware/sketch tes sudah ter-upload |
| LED tidak menyala | Kaki panjang (+) di sisi resistor; katoda ke rail − |
| Buzzer diam | Polaritas +/−; buzzer aktif berbunyi bila diberi 3V3 langsung |
| Tombol selalu terbaca ditekan | Pastikan tombol menyeberangi celah; pakai kaki diagonal seperti tabel |
| Saklar selalu AMAN | Jumper `e18` ke `J−` |
| LDR selalu 0 atau 4095 | `j24` ke J+, resistor `c24`–`c27`, `e27` ke J− |
| SW-420 tidak merespons | Putar potensiometer biru modul sampai LED modul berkedip saat diketuk |
| Kabel di sisi ESP32 terasa sempit | Lubang bebas mepet dengan badan ESP32; tancapkan kabel sedikit miring keluar |
| ESP32 restart saat buzzer bunyi | Kabel USB/power bank lemah; ganti kabel data yang lebih baik |
| Power bank mati saat light sleep | Fitur auto-shutoff power bank; tekan tombol power bank atau pakai USB laptop |
