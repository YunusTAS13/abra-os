#!/bin/bash
set -e
cd "$(dirname "$0")"
B=build; mkdir -p $B
X=${CROSS:-}
CC=${CC:-${X}gcc}
LD=${LD:-${X}ld}
OBJCOPY=${OBJCOPY:-${X}objcopy}
READELF=${READELF:-${X}readelf}
CF="-O2 -ffreestanding -fPIE -fno-stack-protector -mno-red-zone -fno-tree-loop-distribute-patterns -fno-builtin-memcpy -fno-builtin-memset -fvisibility=hidden -fno-delete-null-pointer-checks -Wall -Wno-misleading-indentation -fno-asynchronous-unwind-tables -mno-avx -std=gnu11"
SRCS="lib fs gfx plat usb gui net snd apps1 apps2 apps3 media main"
OBJS=""
for f in $SRCS; do
    if [ -f src/$f.c ]; then $CC $CF -c src/$f.c -o $B/$f.o; OBJS="$OBJS $B/$f.o"; fi
done
$CC -c src/start.S -o $B/start.o
$LD -pie --no-dynamic-linker -z norelro -z noexecstack -T src/link.ld $B/start.o $OBJS -o $B/kernel.elf
$READELF -r $B/kernel.elf > $B/relocations.txt
if grep -v -E "RELATIVE|Relocation|Offset|^$|There are no relocations" $B/relocations.txt; then
    echo "HATA: RELATIVE disi relocation" >&2
    exit 1
fi
$OBJCOPY -O binary $B/kernel.elf $B/kernel.raw
ls -l $B/kernel.raw
