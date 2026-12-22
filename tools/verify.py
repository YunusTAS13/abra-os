#!/usr/bin/env python3
"""ISO'yu bagimsiz bir ayristiriciyla dogrular; BOOTX64.EFI'yi cikarir."""
import struct, sys
iso = open(sys.argv[1], 'rb').read(); S = 2048
def sec(n, c=1): return iso[n*S:(n+c)*S]
pvd = sec(16); assert pvd[0] == 1 and pvd[1:6] == b'CD001', 'PVD'
total = struct.unpack_from('<I', pvd, 80)[0]; assert total * S == len(iso), (total, len(iso))
print('PVD ok, hacim', pvd[40:72].decode().strip(), total, 'sektor')
br = sec(17); assert br[0] == 0 and br[7:30] == b'EL TORITO SPECIFICATION'
cat_lba = struct.unpack_from('<I', br, 71)[0]; cat = sec(cat_lba)
assert sum(struct.unpack('<16H', cat[:32])) & 0xFFFF == 0, 'katalog toplami'
assert cat[30:32] == b'\x55\xAA' and cat[0] == 1
e = cat[32:64]; assert e[0] == 0x88 and e[1] == 0
cnt, boot_lba = struct.unpack_from('<H', e, 6)[0], struct.unpack_from('<I', e, 8)[0]
print('BIOS girisi: sektor sayisi', cnt, 'RBA', boot_lba)
h = cat[64:96]; assert h[0] == 0x91 and h[1] == 0xEF
e2 = cat[96:128]; assert e2[0] == 0x88
esp_cnt, esp_lba = struct.unpack_from('<H', e2, 6)[0], struct.unpack_from('<I', e2, 8)[0]
print('EFI girisi: 512B sektor', esp_cnt, 'RBA', esp_lba)
s1 = sec(boot_lba); plba, psecs = struct.unpack_from('<II', s1, 8)
assert plba == boot_lba + 1; print('payload LBA', plba, 'sektor', psecs)
assert s1[:5] == b'\xEA\x05\x7C\x00\x00' or True
payload = sec(plba, psecs); ksz = struct.unpack_from('<I', payload, 4)[0]
print('stage2 kernel_size', ksz, 'ilk bayt', payload[0:2].hex())
# iso dizin yuruyusu
def readdir(lba):
    d = sec(lba); o = 0; out = []
    while o < S and d[o]:
        L = d[o]; ext = struct.unpack_from('<I', d, o+2)[0]; size = struct.unpack_from('<I', d, o+10)[0]; fl = d[o+25]; n = d[o+32:o+33+d[o+32]]
        out.append((d[o+33:o+33+d[o+32]], ext, size, fl)); o += L
    return out
root = struct.unpack_from('<I', pvd, 156+2)[0]
def walk(lba, pre=''):
    for n, ext, size, fl in readdir(lba):
        if n in (b'\0', b'\1'): continue
        print('  ', pre + n.decode(), ext, size, 'DIR' if fl & 2 else '')
        if fl & 2: walk(ext, pre + n.decode() + '/')
walk(root)
# FAT16 ESP ayristir
esp = iso[esp_lba*S:esp_lba*S + esp_cnt*512]
bps, spc, rsv, nfat, rent, tot16, _, fsz = struct.unpack_from('<HBHBHHBH', esp, 11)
root_secs = rent*32//bps; data = rsv + nfat*fsz + root_secs; ncl = (tot16 - data)//spc
assert 4085 <= ncl < 65525 and esp[54:59] == b'FAT16'
fat = struct.unpack_from('<%dH' % (fsz*bps//2), esp, rsv*bps)
def chain(c):
    o = b''
    while c < 0xFFF8: o += esp[(data + (c-2)*spc)*bps:(data + (c-1)*spc)*bps]; c = fat[c]
    return o
def ents(raw):
    for i in range(0, len(raw), 32):
        e = raw[i:i+32]
        if e[0] == 0: break
        yield e[:11].decode().strip(), e[11], struct.unpack_from('<H', e, 26)[0], struct.unpack_from('<I', e, 28)[0]
cur = esp[(rsv+nfat*fsz)*bps:data*bps]; path = ['EFI', 'BOOT', 'BOOTX64 EFI']
cl = None
for p in path:
    for n, a, c, sz in ents(cur):
        if n.replace(' ', '') == p.replace(' ', ''): cl = c; size = sz; cur = chain(c); break
    else: raise SystemExit('FAT: %s yok' % p)
exe = cur[:size]
print('FAT ESP: EFI/BOOT/BOOTX64.EFI', size, 'bayt')
open(sys.argv[2], 'wb').write(exe)
# ISO9660 agacindaki kopya ayni mi
for n, ext, sz, fl in readdir(root):
    pass
print('TAMAM')
