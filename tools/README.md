# tools/ — Skrip bantu commit

## build_history.ps1 (Cara B — satu laptop)
Membuat 16 commit bergilir A1→A2→A3→A4 (4 putaran) secara otomatis, dengan *author*
tiap commit diganti sesuai anggota.

### Langkah
1. Pastikan **semua file proyek sudah ada** di root repo tetapi **belum di-commit**
   (`git status` menampilkan semuanya sebagai *untracked*).
2. Buka `build_history.ps1`, isi **email GitHub** tiap anggota di blok `$Members`
   (pakai email yang terverifikasi di akun GitHub masing-masing).
3. Dari root repo, jalankan:
   ```powershell
   powershell -ExecutionPolicy Bypass -File tools\build_history.ps1
   ```
4. Periksa hasil:
   ```powershell
   git log --oneline --format="%h %an  %s"
   ```
5. Push:
   ```powershell
   git push origin main
   ```

> Catatan: commit ter-link ke akun GitHub hanya jika email author = email terdaftar
> di akun tersebut. Email yang belum diisi akan diperingatkan oleh skrip.

> Jika ingin mengulang dari awal (hati-hati, hapus history lokal yang belum di-push):
> `git update-ref -d HEAD` lalu `git reset`. Jangan pakai `--force` pada repo yang
> sudah dibagikan.

## Cara A (tiap laptop sendiri)
Lihat `../docs/COMMIT_GUIDE.md` bagian "Cara A". Tidak butuh skrip ini.
