#!/bin/bash
# Çekirdek + bootloader'ları derler, hibrit BIOS/UEFI ISO üretir ve doğrular.
# Gereksinim: gcc, binutils (ld, objcopy, nm, readelf), python3 (ek paket gerekmez).
set -e
cd "$(dirname "$0")"
bash build.sh
bash boot/build.sh
OUT="${1:-build/abra-os.iso}"
python3 tools/mkiso.py "$OUT"
python3 tools/verify.py "$OUT"
