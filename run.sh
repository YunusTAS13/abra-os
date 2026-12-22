#!/bin/bash
cd "$(dirname "$0")"; mkdir -p /tmp/shots; rm -f /tmp/shots/*
gcc -O1 -w -o build/harness host/harness.c && timeout 60 ./build/harness ${1:-1280} ${2:-720}; echo rc=$?
python3 -c "
from PIL import Image
import glob
for f in glob.glob('/tmp/shots/*.ppm'): Image.open(f).save(f[:-4]+'.png')
"
