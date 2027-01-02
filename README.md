<div align="center">

![ABRA OS](screenshots/banner.png)

# ABRA OS

**Sıfırdan yazılmış x86-64 işletim sistemi** — kendi bootloader'ı, kendi çekirdeği, kendi grafik katmanı, pencere yöneticisi ve 9 uygulaması.

[![Lisans: MIT](https://img.shields.io/badge/lisans-MIT-brightgreen.svg)](LICENSE)
[![Platform: x86-64](https://img.shields.io/badge/platform-x86--64-blue.svg)](#)
[![Önyükleme: BIOS + UEFI](https://img.shields.io/badge/%C3%B6ny%C3%BCkleme-BIOS%20%2B%20UEFI-orange.svg)](#)
[![Dil: C + Assembly](https://img.shields.io/badge/dil-C%20%2B%20Assembly-00599C.svg)](#)

Tek bir hibrit ISO hem **Legacy BIOS (MBR/CSM)** hem de **64-bit UEFI** ile açılır.<br>
Ventoy, QEMU veya USB'ye `dd` / Rufus (DD modu) ile yazılarak kullanılabilir.

</div>

> Harici bir bootloader (GRUB vb.), libc ya da hazır GUI kütüphanesi kullanılmaz.

---

## Ekran Görüntüleri

| Masaüstü ve Not Defteri | |
|---|---|
| ![Masaüstü ve Not Defteri](screenshots/01_masaustu_notdefteri.png) | |

| Açılış ekranı | Başlat menüsü |
|---|---|
| ![Açılış ekranı](screenshots/00_acilis_ekrani.png) | ![Başlat menüsü](screenshots/02_baslat_menusu.png) |

| Boya | Terminal |
|---|---|
| ![Boya](screenshots/05_boya.png) | ![Terminal](screenshots/04_terminal.png) |

| Ayarlar | Mayın Tarlası |
|---|---|
| ![Ayarlar](screenshots/07_ayarlar.png) | ![Mayın Tarlası](screenshots/08_mayin_tarlasi.png) |

![Gün batımı teması](screenshots/10_tema_gun_batimi.png)

> Ekran görüntüleri 1.0 sürümüne aittir.

## Özellikler

- **Hibrit önyükleme:** El Torito no-emulation BIOS girişi + FAT16 ESP içinde `EFI/BOOT/BOOTX64.EFI`. Harici araç olmadan, `tools/mkiso.py` ile Python'da elle üretilen ISO9660 + El Torito + PE/COFF + FAT16 imajı.
- **BIOS yolu:** MBR → stage1 → stage2 (A20, E820 bellek haritası, VBE/EDID ile çözünürlük seçimi, uzun moda geçiş).
- **UEFI yolu:** GOP framebuffer ve firmware klavye/fare protokolleri (USB dahil).
- **Çekirdek:** freestanding C (`-ffreestanding -mno-red-zone`), kendi heap allocator'ı (`kmalloc`/`kfree`), string/UTF-8 yardımcıları, TR büyük/küçük harf dönüşümü, kesme/istisna yakalayıcı ve panik ekranı.
- **Grafik:** yazılımsal framebuffer, bölge bazlı kirli dikdörtgen ile kısmi çizim, klip dikdörtgeni, `rep stosl` dolgular, gömülü 9×18 bitmap JetBrains Mono font, yazılımsal fare imleci.
- **Pencere yöneticisi:** taşıma, boyutlandırma, küçültme/büyütme/kapatma, `Alt+Tab`, `Alt+F4`, görev çubuğu, başlat menüsü, 4 tema, 3 arayüz ölçeği.
- **Uygulamalar:**
  - **Not Defteri** — seçim, kopyala/kes/yapıştır, Ctrl+S / Ctrl+O / Ctrl+N, dosya kaydetme
  - **Hesap Makinesi** — ifade ayrıştırıcı ve geçmiş
  - **Boya** — kalem, silgi, çizgi, dikdörtgen, dolgu, 16 renk paleti
  - **Terminal** — `yardim`, `hesapla`, `bellek`, `ls`, `kaydet`, `oku`, `sil`, `kopyala`, `ac`, `saat`, `klavye`, `kapat`…
  - **Dosyalar**, **Yılan**, **Mayın Tarlası** (sağ tık bayrak, `R` yeni oyun), **Ayarlar**, **Sistem**
- **RAM disk:** dosyalar RAM'de tutulur; kapatınca silinir.
- **Test altyapısı:** aynı çekirdeği ana makinede (platform = HOST) çalıştırıp sahte girdi ve PPM ekran görüntüleri üreten `host/harness.c` + `host/script.h`, UEFI başlatan `host/efitest.c`, ISO doğrulayıcı `tools/verify.py`, font üretici `tools/genfont.py`.

## Kısayollar

| Tuş | İşlev |
|---|---|
| `Alt+F4` | Pencereyi kapat |
| `Alt+Tab` | Pencere değiştir |
| `Ctrl+S` / `Ctrl+O` / `Ctrl+N` | Not Defteri: kaydet / aç / yeni |
| `Ctrl+A` / `C` / `X` / `V` | Not Defteri: tümünü seç / kopyala / kes / yapıştır |
| Terminal'de `yardim` | Komut listesi |

Not: BIOS yolunda klavye/fare PS/2 üzerinden okunur (USB klavye/fare için BIOS'un "USB legacy" desteği gerekir). UEFI yolunda firmware protokolleri kullanılır.

## Kaynak Yapısı

```
abra/
├── boot/          mbr.S, stage1.S, stage2.S — BIOS bootloader'ı (GAS)
├── src/
│   ├── start.S    UEFI giriş noktası ve çekirdek başlangıcı
│   ├── link.ld    PIE linker betiği
│   ├── main.c     çekirdek başlangıcı, splash, panik ekranı
│   ├── kdefs.h    ortak tipler, BootInfo, pencere/uygulama arayüzleri
│   ├── lib.c      memcmp/str*, UTF-8, heap, ksnprintf
│   ├── plat.c     PS/2, UEFI, GOP blit, ACPI, saat, CPU, istisnalar
│   ├── gfx.c      framebuffer, çizim, metin, blit, kirli bölge
│   ├── gui.c      pencere yöneticisi, görev çubuğu, menü, temalar
│   ├── apps1.c    dosya sistemi (RAM), Not Defteri, Hesap Makinesi, Boya
│   ├── apps2.c    Terminal, Dosyalar, Yılan, Ayarlar, Sistem
│   ├── apps3.c    Mayın Tarlası ve ortak açılış yardımcıları
│   └── font.h     gömülü bitmap font (genfont.py üretimi)
├── host/          ana makinede test harness'ı ve senaryo script'i
├── tools/         mkiso.py, verify.py, genfont.py
├── licenses/      JetBrains Mono — SIL OFL 1.1
├── LICENSE        MIT lisansı
├── screenshots/
├── build.sh       çekirdek derleme (gcc + ld + objcopy)
├── boot/build.sh  bootloader derleme (gcc + ld + objcopy)
├── build-iso.sh   çekirdek + boot + ISO üretimi + doğrulama
└── run.sh         host harness'ı ile ekran görüntüsü testi (Pillow gerekir)
```

## Derleme ve Çalıştırma

Gereksinimler: Linux (veya WSL/msys2) üzerinde `gcc`, `binutils` (`ld`, `objcopy`, `nm`, `readelf`), `python3`.

```bash
# Hibrit ISO üret (build/abra-os.iso)
bash build-iso.sh

# QEMU ile dene
qemu-system-x86_64 -m 128M -cdrom build/abra-os.iso -boot d -vga std
```

Hazır ISO: [Releases](../../releases) sayfasındaki `abra-os-1.0.iso` dosyası.

Host harness'ı (yalnızca ana makinede, Linux):

```bash
bash run.sh           # /tmp/shots altına PPM/PNG ekran görüntüleri
```

## Durum ve Sınırlar

Bu proje bir öğrenme / prototip işletim sistemidir; günlük kullanım için tasarlanmamıştır:

- Tek adres alanı, ring 3 / kullanıcı modu yok; uygulamalar çekirdekle aynı ikilide derlenir.
- Sanal bellek, multitasking/scheduler ve kesme tabanlı sürücüler yok; girdi çerçeve döngüsünde yoklanır.
- Kalıcı disk sürücüsü veya dosya sistemi yok; dosyalar RAM diskte tutulur.
- En az 64 MB RAM gerekir (QEMU'da 128 MB ile test edilmiştir).

Projenin devamı niteliğindeki Rust tabanlı çekirdek denemesi: [YunusTAS13/archon](https://github.com/YunusTAS13/archon).

## Lisans ve Kaynaklar

- Lisans: [MIT](LICENSE) — Copyright (c) 2026 Yunus TAŞ. Kod ve belgeler MIT lisansı ile özgürce kullanılabilir, değiştirilebilir ve dağıtılabilir.
- Kaynak kodu: Yunus TAŞ — [YunusTAS13](https://github.com/YunusTAS13)
- Arayüz fontu: [JetBrains Mono](https://github.com/JetBrains/JetBrainsMono), SIL Open Font License 1.1 — metin `licenses/JetBrainsMono-OFL.txt` (ISO içinde `FONTLIC.TXT`). Font MIT lisansı kapsamında değildir, kendi OFL lisansına tabidir.
