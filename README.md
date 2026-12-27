# ABRA OS 1.1

## Yerel geliştirme kopyası

Bu kopyada bellek ayırıcısının 16 bayt hizalaması ve taşma kontrolleri
düzeltildi. UTF-8 yardımcıları dört baytlı kod noktalarını doğrular.
RAM dosya sistemi ayrı bir `src/fs.c` modülüne taşındı ve geçersiz
dosya adları ile boyut taşmaları reddediliyor. Bağlama hataları artık
derleme betiğinde gizlenmiyor.

Çekirdek yardımcılarını Linux üzerinde şu komutla test edebilirsiniz.

```bash
bash tests/run-core.sh
```

Testler bellek hizalamasını, ayırma ve birleştirmeyi, UTF-8 dönüşümünü
ve RAM dosya sistemi işlemlerini kapsar. ISO üretimi için aşağıdaki
Linux/ELF araç zinciri gereksinimleri geçerlidir.

Sıfırdan yazılmış, x86-64 işletim sistemi: kendi bootloader'ı, kendi çekirdeği, kendi grafik katmanı, pencere yöneticisi, ağ yığını ve 9 uygulaması. Harici bir bootloader (GRUB vb.), libc ya da hazır GUI kütüphanesi kullanılmaz.

**1.1 yenilikleri:** yeniden tasarlanan renkli arayüz (gradyan duvar kağıdı, yuvarlatılmış pencereler, renkli simgeler, yeni başlat menüsü ve açılış ekranı), 4 yeni tema (Okyanus, Orman, Batım, Grafit) ve ağ desteği (Intel e1000, DHCP, ARP/IPv4/ICMP, `ip` ve `ping` komutları).

> Not: `screenshots/` klasöründeki görüntüler 1.0 sürümüne aittir; 1.1 arayüzü bu kaynaklardan derlenen ISO'da görülür.

Tek bir hibrit ISO hem **Legacy BIOS (MBR/CSM)** hem de **64-bit UEFI** ile açılır; Ventoy, QEMU veya USB'ye `dd` / Rufus (DD modu) ile yazılarak kullanılabilir.

![Masaüstü ve Not Defteri](screenshots/01_masaustu_notdefteri.png)

## Ekran Görüntüleri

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

## Özellikler

- **Hibrit önyükleme:** El Torito no-emulation BIOS girişi + FAT16 ESP içinde `EFI/BOOT/BOOTX64.EFI`. Harici araç olmadan, `tools/mkiso.py` ile Python'da elle üretilen ISO9660 + El Torito + PE/COFF + FAT16 imajı.
- **BIOS yolu:** MBR → stage1 → stage2 (A20, E820 bellek haritası, VBE/EDID ile çözünürlük seçimi, uzun moda geçiş).
- **UEFI yolu:** GOP framebuffer ve firmware klavye/fare protokolleri (USB dahil).
- **Çekirdek:** freestanding C (`-ffreestanding -mno-red-zone`), kendi heap allocator'ı (`kmalloc`/`kfree`), string/UTF-8 yardımcıları, TR büyük/küçük harf dönüşümü, kesme/istisna yakalayıcı ve panik ekranı.
- **Grafik:** yazılımsal framebuffer, bölge bazlı kirli dikdörtgen ile kısmi çizim, klip dikdörtgeni, `rep stosl` dolgular, gömülü 9×18 bitmap JetBrains Mono font, yazılımsal fare imleci.
- **Pencere yöneticisi:** taşıma, boyutlandırma, küçültme/büyütme/kapatma, `Alt+Tab`, `Alt+F4`, görev çubuğu, başlat menüsü, 4 tema (Okyanus, Orman, Batım, Grafit), 3 arayüz ölçeği.
- **Ağ (1.1):** PCI taraması, Intel e1000 sürücüsü, DHCP istemcisi (statik `10.0.2.15` yedeği), ARP, IPv4, ICMP echo (hem ping atma hem yanıtlama), UDP ve DNS istemcisi. Terminalde `ip` / `ag` / `ifconfig` ve `ping <adres> [adet]` komutları.
- **Uygulamalar:**
  - **Not Defteri** — seçim, kopyala/kes/yapıştır, Ctrl+S / Ctrl+O / Ctrl+N, dosya kaydetme
  - **Hesap Makinesi** — ifade ayrıştırıcı ve geçmiş
  - **Boya** — kalem, silgi, çizgi, dikdörtgen, dolgu, 16 renk paleti
  - **Terminal** — `yardim`, `hesapla`, `bellek`, `ls`, `kaydet`, `oku`, `sil`, `kopyala`, `ac`, `saat`, `klavye`, `ip`, `ping`, `kapat`…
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
│   ├── net.c      PCI, e1000, ARP/IPv4/ICMP/UDP/DHCP/DNS, ping
│   ├── gfx.c      framebuffer, çizim, metin, blit, kirli bölge
│   ├── gui.c      pencere yöneticisi, görev çubuğu, menü, temalar
│   ├── apps1.c    dosya sistemi (RAM), Not Defteri, Hesap Makinesi, Boya
│   ├── apps2.c    Terminal, Dosyalar, Yılan, Ayarlar, Sistem
│   ├── apps3.c    Mayın Tarlası ve ortak açılış yardımcıları
│   └── font.h     gömülü bitmap font (genfont.py üretimi)
├── host/          ana makinede test harness'ı ve senaryo script'i
├── tools/         mkiso.py, verify.py, genfont.py
├── licenses/      JetBrains Mono — SIL OFL 1.1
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

# QEMU ile dene (ağ için e1000 + kullanıcı modu ağ gerekir)
qemu-system-x86_64 -m 128M -cdrom build/abra-os.iso -boot d -vga std \
  -netdev user,id=n0 -device e1000,netdev=n0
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
- Ağ yığını yalnızca e1000 (QEMU varsayılanı) ile çalışır; TCP yoktur (UDP/ICMP/DHCP/DNS). QEMU slirp dışarıya ICMP geçirmediği için `ping 10.0.2.2` (ağ geçidi) çalışır, internet adreslerine ping zaman aşımına uğrar; slirp DNS sunucusu (10.0.2.3) bu kurulumda yanıt vermediğinden alan adı çözümleme sınırlıdır. MP3/MP4/PNG oynatma henüz yoktur.

Projenin devamı niteliğindeki Rust tabanlı çekirdek denemesi: [YunusTAS13/archon](https://github.com/YunusTAS13/archon).

## Lisans ve Kaynaklar

- Kaynak kodu: Yunus TAŞ — [YunusTAS13](https://github.com/YunusTAS13)
- Arayüz fontu: [JetBrains Mono](https://github.com/JetBrains/JetBrainsMono), SIL Open Font License 1.1 — metin `licenses/JetBrainsMono-OFL.txt` (ISO içinde `FONTLIC.TXT`).
