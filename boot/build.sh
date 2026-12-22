#!/bin/bash
# boot/*.S -> build/{mbr,stage1,stage2}.{o,elf,bin}
set -e
cd "$(dirname "$0")/.."
B=build; mkdir -p $B
build_one() {
    local name="$1" base="$2"
    gcc -c "boot/$name.S" -o "$B/$name.o"
    ld -Ttext="$base" -o "$B/$name.elf" "$B/$name.o"
    objcopy -O binary "$B/$name.elf" "$B/$name.bin"
}
build_one mbr    0x600
build_one stage1 0x7C00
build_one stage2 0x8800
