#!/bin/bash
set -e
cd "$(dirname "$0")"
B=build; mkdir -p $B
CF="-O2 -ffreestanding -fPIE -fno-stack-protector -mno-red-zone -fno-tree-loop-distribute-patterns -fno-builtin-memcpy -fno-builtin-memset -fvisibility=hidden -fno-delete-null-pointer-checks -Wall -Wno-misleading-indentation -fno-asynchronous-unwind-tables -mno-avx -std=gnu11"
for f in lib gfx plat gui apps1 apps2 apps3 main; do gcc $CF -c src/$f.c -o $B/$f.o; done
gcc -c src/start.S -o $B/start.o
ld -pie --no-dynamic-linker -z norelro -z noexecstack -T src/link.ld $B/start.o $B/lib.o $B/gfx.o $B/plat.o $B/gui.o $B/apps1.o $B/apps2.o $B/apps3.o $B/main.o -o $B/kernel.elf 2>&1 | grep -v -E "RWX|deprecated" || true
objcopy -O binary $B/kernel.elf $B/kernel.raw
readelf -r $B/kernel.elf | grep -v -E "RELATIVE|Relocation|Offset|^$" && { echo "HATA: RELATIVE disi relocation"; exit 1; } || true
ls -l $B/kernel.raw
