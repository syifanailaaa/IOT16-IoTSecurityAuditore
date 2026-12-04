# Broker MQTT Lokal (Mosquitto) — Alternatif HiveMQ

Penanggung jawab: **mdaffrzk1** (laptop ini menjalankan Mosquitto + Node-RED).

HiveMQ publik (`broker.hivemq.com`) dipakai sebagai **default** karena tanpa setup.
Mosquitto lokal dipakai bila ingin demo lebih stabil (tidak bergantung internet)
atau ingin menguji kredensial MQTT (I1).

## 1. Instalasi (Windows)
1. Unduh installer dari <https://mosquitto.org/download/> lalu pasang
   (contoh folder: `C:\Program Files\mosquitto`).
2. Salin `mosquitto.conf` di folder ini ke folder instalasi, atau jalankan
   langsung dengan `-c` seperti di bawah.

## 2. Menjalankan
```powershell
cd "C:\Program Files\mosquitto"
.\mosquitto.exe -c "D:\FINPRO IoT\IOT16-IoTSecurityAuditore\nodered\mosquitto\mosquitto.conf" -v
```
Biarkan jendela ini terbuka selama demo.

## 3. Cari IP laptop (untuk diisi ke firmware)
```powershell
ipconfig | findstr IPv4
```
Ambil IP di jaringan hotspot (mis. `192.168.43.100`).

## 4. Arahkan firmware ke broker lokal
Di **kedua** `*_config.h` (auditor & target):
```c
#define USE_LOCAL_MOSQUITTO  1
#define MQTT_HOST  "192.168.43.100"   // ganti dengan IP laptop
```
Di Node-RED, ubah node `mqtt-broker` (Broker IoT16): Server = IP laptop, Port = 1883.

## 5. (Opsional) Uji kredensial MQTT (I1)
```powershell
cd "C:\Program Files\mosquitto"
.\mosquitto_passwd.exe -c C:\mosquitto\passwd smartnode
```
Lalu di `mosquitto.conf`: nonaktifkan `allow_anonymous true`, aktifkan
`allow_anonymous false` + `password_file`. Isi `MQTT_USER`/`MQTT_PASS` di firmware.

## Catatan Firewall
Saat pertama kali `mosquitto.exe` jalan, izinkan akses di prompt Windows Firewall
(jaringan Private) agar ESP32 bisa terhubung.
