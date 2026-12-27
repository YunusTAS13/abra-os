#!/bin/bash
set -eu
cd "$(dirname "$0")/.."
mkdir -p build
${CC:-gcc} -std=gnu11 -O1 -ffreestanding -fno-builtin -ffunction-sections -fdata-sections \
    tests/core_test.c src/lib.c src/fs.c -o build/core-test
./build/core-test
echo "Core tests passed."
