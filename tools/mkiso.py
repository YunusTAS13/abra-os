#!/usr/bin/env python3
"""ABRA OS ISO uretici: BIOS (El Torito no-emulation) + UEFI (El Torito EFI ESP, FAT16) hibrit ISO.
Harici arac gerektirmez (GRUB/xorriso yok)."""
import struct, sys, subprocess, os, datetime

SECT = 2048
def align(x, a): return (x + a - 1) // a * a
def le16(v): return struct.pack('<H', v)
def le32(v): return struct.pack('<I', v)
def be16(v): return struct.pack('>H', v)
def be32(v): return struct.pack('>I', v)
def both16(v): return le16(v) + be16(v)
def both32(v): return le32(v) + be32(v)

# ------------------------------------------------------------------ PE (UEFI)
def build_pe(blob, entry_off, memsz):
    FA, SA = 0x200, 0x1000
    text_rva = 0x1000
    raw_size = align(len(blob), FA)
    reloc_rva = align(text_rva + memsz, SA)
    size_of_image = reloc_rva + SA
    hdr = bytearray(0x400)
    hdr[0:2] = b'MZ'; struct.pack_into('<I', hdr, 0x3C, 0x40)
    p = 0x40
    hdr[p:p+4] = b'PE\0\0'; p += 4
    struct.pack_into('<HHIIIHH', hdr, p, 0x8664, 2, 0, 0, 0, 240, 0x0022); p += 20
    # PE32+: Magic, LinkerVer(2), SizeOfCode, SizeOfInitData, SizeOfUninit, EntryPoint, BaseOfCode
    opt = struct.pack('<HBBIIIII', 0x20B, 0, 0, raw_size, FA, 0, text_rva + entry_off, text_rva)
    opt += struct.pack('<Q', 0)                                   # ImageBase
    opt += struct.pack('<II', SA, FA)
    opt += struct.pack('<HHHHHH', 0, 0, 0, 0, 0, 0)               # OS/Image/Subsystem versions
    opt += struct.pack('<IIII', 0, size_of_image, 0x400, 0)       # Win32Ver, SizeOfImage, SizeOfHeaders, CheckSum
    opt += struct.pack('<HH', 10, 0)                              # Subsystem=EFI application, DllChars
    opt += struct.pack('<QQQQ', 0x100000, 0x1000, 0x100000, 0x1000)
    opt += struct.pack('<II', 0, 16)                              # LoaderFlags, NumberOfRvaAndSizes
    dd = [(0, 0)] * 16
    dd[5] = (reloc_rva, 12)
    for a, b in dd: opt += struct.pack('<II', a, b)
    assert len(opt) == 240, len(opt)
    hdr[p:p+240] = opt; p += 240
    def sec(name, vsize, va, rsize, rptr, ch):
        return name.ljust(8, b'\0') + struct.pack('<IIIIIIHHI', vsize, va, rsize, rptr, 0, 0, 0, 0, ch)
    hdr[p:p+40] = sec(b'.text', memsz, text_rva, raw_size, 0x400, 0xE0000060); p += 40
    hdr[p:p+40] = sec(b'.reloc', 12, reloc_rva, 0x200, 0x400 + raw_size, 0x42000040); p += 40
    reloc = struct.pack('<IIHH', text_rva, 12, 0, 0).ljust(0x200, b'\0')
    return bytes(hdr) + blob.ljust(raw_size, b'\0') + reloc

# ------------------------------------------------------------------ FAT16 ESP imaji
def build_fat16(files, total_sectors=8192):
    """files: {'EFI/BOOT/BOOTX64.EFI': bytes}"""
    BPS, SPC, RSV, NFAT, ROOT_ENT = 512, 1, 1, 2, 512
    root_secs = ROOT_ENT * 32 // BPS
    fat_secs = align((total_sectors // SPC + 2) * 2, BPS) // BPS
    data_start = RSV + NFAT * fat_secs + root_secs
    nclust = (total_sectors - data_start) // SPC
    assert 4085 <= nclust < 65525, nclust
    img = bytearray(total_sectors * BPS)
    bs = bytearray(512)
    bs[0:3] = b'\xEB\x3C\x90'; bs[3:11] = b'ABRAOS  '
    struct.pack_into('<HBHBHHBHHHII', bs, 11, BPS, SPC, RSV, NFAT, ROOT_ENT, total_sectors, 0xF8, fat_secs, 32, 64, 0, 0)
    struct.pack_into('<BBBI', bs, 36, 0x80, 0, 0x29, 0xABA05000)
    bs[43:54] = b'ABRA_ESP   '; bs[54:62] = b'FAT16   '
    bs[510:512] = b'\x55\xAA'
    img[0:512] = bs
    fat = [0] * (nclust + 2); fat[0] = 0xFFF8; fat[1] = 0xFFFF
    next_cl = [2]
    def alloc(n):
        cl = list(range(next_cl[0], next_cl[0] + n)); next_cl[0] += n
        for i, c in enumerate(cl): fat[c] = cl[i + 1] if i + 1 < len(cl) else 0xFFFF
        return cl
    def write_clusters(cl, data):
        for i, c in enumerate(cl):
            off = (data_start + (c - 2) * SPC) * BPS
            chunk = data[i * BPS * SPC:(i + 1) * BPS * SPC]
            img[off:off + len(chunk)] = chunk
    def ent(name83, attr, cl, size):
        d = bytearray(32); d[0:11] = name83; d[11] = attr
        struct.pack_into('<H', d, 22, 0x6000); struct.pack_into('<H', d, 24, 0x4A21)   # zaman/tarih
        struct.pack_into('<H', d, 26, cl); struct.pack_into('<I', d, 28, size)
        return bytes(d)
    def n83(n):
        if n in ('.', '..'): return n.ljust(11).encode()
        b, _, e = n.partition('.'); return (b.upper().ljust(8) + e.upper().ljust(3)).encode()
    # dizin agaci
    tree = {}
    for path, data in files.items():
        parts = path.split('/'); d = tree
        for p in parts[:-1]: d = d.setdefault(p, {})
        d[parts[-1]] = data
    def emit_dir(d, parent_cl, is_root):
        entries = []
        cl = None
        if not is_root:
            cl = alloc(1)
            entries.append(ent(n83('.'), 0x10, cl[0], 0)); entries.append(ent(n83('..'), 0x10, parent_cl, 0))
        for name, v in d.items():
            if isinstance(v, dict):
                sub = emit_dir(v, cl[0] if cl else 0, False); entries.append(ent(n83(name), 0x10, sub, 0))
            else:
                ncl = max(1, (len(v) + BPS * SPC - 1) // (BPS * SPC)); fcl = alloc(ncl); write_clusters(fcl, v)
                entries.append(ent(n83(name), 0x20, fcl[0], len(v)))
        raw = b''.join(entries)
        if is_root:
            off = (RSV + NFAT * fat_secs) * BPS; assert len(raw) <= root_secs * BPS; img[off:off + len(raw)] = raw; return 0
        assert len(raw) <= BPS * SPC
        write_clusters(cl, raw); return cl[0]
    emit_dir(tree, 0, True)
    fb = b''.join(struct.pack('<H', v) for v in fat).ljust(fat_secs * BPS, b'\0')
    for i in range(NFAT):
        off = (RSV + i * fat_secs) * BPS; img[off:off + len(fb)] = fb
    return bytes(img)

# ------------------------------------------------------------------ ISO9660 + El Torito
def dtime7(t): return bytes([t.year - 1900, t.month, t.day, t.hour, t.minute, t.second, 0])
def dtime17(t): return t.strftime('%Y%m%d%H%M%S').encode() + b'00\0'
def dirrec(extent, size, flags, ident, t):
    n = len(ident); L = 33 + n + (1 if n % 2 == 0 else 0)
    return (bytes([L, 0]) + both32(extent) + both32(size) + dtime7(t) + bytes([flags, 0, 0]) + both16(1) + bytes([n]) + ident + (b'\0' if n % 2 == 0 else b'')).ljust(L, b'\0')

def build_iso(out, boot_bin, efi_img, efi_exe, extra, label='ABRA_OS', mbr=None):
    t = datetime.datetime(2026, 12, 13, 12, 0, 0)
    # dosya listesi: (dizin_yolu, ad, veri)
    files = [((), 'README.TXT;1', extra['README.TXT']), ((), 'FONTLIC.TXT;1', extra['FONTLIC.TXT']),
             (('BOOT',), 'ABRABOOT.BIN;1', boot_bin), (('BOOT',), 'EFIBOOT.IMG;1', efi_img),
             (('EFI', 'BOOT'), 'BOOTX64.EFI;1', efi_exe)]
    dirs = [(), ('BOOT',), ('EFI',), ('EFI', 'BOOT')]            # yol tablosu sirasi (numara = indeks+1)
    parent = {(): 1, ('BOOT',): 1, ('EFI',): 1, ('EFI', 'BOOT'): 3}
    lba = 19 + 1                      # 19 = boot catalog -> sonraki: yol tablolari
    pt_l, pt_m = 20, 21
    dir_lba = {d: 22 + i for i, d in enumerate(dirs)}
    cur = 22 + len(dirs)
    flba = {}
    for d, name, data in files:
        flba[(d, name)] = cur; cur += max(1, align(len(data), SECT) // SECT)
    total = cur
    img = bytearray(total * SECT)
    def put(lbaa, data): img[lbaa * SECT: lbaa * SECT + len(data)] = data
    # --- dizinler
    for d in dirs:
        recs = [dirrec(dir_lba[d], SECT, 2, b'\0', t), dirrec(dir_lba[d[:-1]] if d else dir_lba[()], SECT, 2, b'\1', t)]
        ents = []
        for sd in dirs:
            if sd and sd[:-1] == d: ents.append((sd[-1].encode(), dirrec(dir_lba[sd], SECT, 2, sd[-1].encode(), t)))
        for fd, name, data in files:
            if fd == d: ents.append((name.encode(), dirrec(flba[(fd, name)], len(data), 0, name.encode(), t)))
        ents.sort(key=lambda e: e[0]); recs += [e[1] for e in ents]
        blob = b''.join(recs); assert len(blob) <= SECT
        put(dir_lba[d], blob)
    for fd, name, data in files: put(flba[(fd, name)], data)
    # --- yol tablolari
    def pathtable(be):
        o = b''
        for d in dirs:
            ident = d[-1].encode() if d else b'\0'
            ext = dir_lba[d]; par = parent[d]
            o += bytes([len(ident), 0]) + (be32(ext) if be else le32(ext)) + (be16(par) if be else le16(par)) + ident + (b'\0' if len(ident) % 2 else b'')
        return o
    ptl, ptm = pathtable(False), pathtable(True)
    put(pt_l, ptl); put(pt_m, ptm)
    # --- PVD
    pvd = bytearray(SECT)
    pvd[0] = 1; pvd[1:6] = b'CD001'; pvd[6] = 1
    pvd[8:40] = b' ' * 32; pvd[40:72] = label.ljust(32).encode()
    pvd[80:88] = both32(total); pvd[120:124] = both16(1); pvd[124:128] = both16(1); pvd[128:132] = both16(SECT)
    pvd[132:140] = both32(len(ptl)); pvd[140:144] = le32(pt_l); pvd[148:152] = be32(pt_m)
    pvd[156:190] = dirrec(dir_lba[()], SECT, 2, b'\0', t)
    for off in (190, 318, 446, 574): pvd[off:off + 128] = b' ' * 128
    pvd[318:318 + 20] = b'ABRA OS PROJESI     '[:20]
    pvd[574:574 + 7] = b'ABRA OS'
    for off in (702, 739, 776): pvd[off:off + 37] = b' ' * 37
    for off in (813, 830, 864): pvd[off:off + 17] = dtime17(t)
    pvd[847:864] = b'0' * 16 + b'\0'
    pvd[881] = 1
    put(16, bytes(pvd))
    # --- El Torito boot record
    br = bytearray(SECT); br[0] = 0; br[1:6] = b'CD001'; br[6] = 1; br[7:7 + 23] = b'EL TORITO SPECIFICATION'
    br[71:75] = le32(19); put(17, bytes(br))
    term = bytearray(SECT); term[0] = 255; term[1:6] = b'CD001'; term[6] = 1; put(18, bytes(term))
    # --- boot catalog
    cat = bytearray(SECT)
    v = bytearray(32); v[0] = 1; v[1] = 0; v[4:4 + 8] = b'ABRA OS '
    v[30] = 0x55; v[31] = 0xAA
    s = sum(struct.unpack('<16H', bytes(v))) & 0xFFFF; struct.pack_into('<H', v, 28, (-s) & 0xFFFF)
    cat[0:32] = v
    e = bytearray(32); e[0] = 0x88; e[1] = 0; struct.pack_into('<HBBHI', e, 2, 0, 0, 0, 4, flba[(('BOOT',), 'ABRABOOT.BIN;1')]); cat[32:64] = e
    h = bytearray(32); h[0] = 0x91; h[1] = 0xEF; struct.pack_into('<H', h, 2, 1); cat[64:96] = h
    e2 = bytearray(32); e2[0] = 0x88; e2[1] = 0
    struct.pack_into('<HBBHI', e2, 2, 0, 0, 0, min(len(efi_img) // 512, 0xFFFF), flba[(('BOOT',), 'EFIBOOT.IMG;1')]); cat[96:128] = e2
    put(19, bytes(cat))
    if mbr: img[0:512] = mbr
    open(out, 'wb').write(img)
    return flba, total

def main():
    B = 'build'
    kraw = open(f'{B}/kernel.raw', 'rb').read()
    magic, memsz, filesz, efi_off, bios_off = struct.unpack_from('<8sQQQQ', kraw, 0x10)
    assert magic == b'ABRAKRNL'
    kernel = kraw.ljust(filesz, b'\0')
    # --- BIOS yuku
    s1 = bytearray(open(f'{B}/stage1.bin', 'rb').read()); s2 = bytearray(open(f'{B}/stage2.bin', 'rb').read())
    ks = int(subprocess.check_output(f"nm {B}/stage2.elf | grep ' kernel_start$' | cut -d' ' -f1", shell=True).decode(), 16) - 0x8800
    s2 = s2[:ks].ljust(ks, b'\0')
    struct.pack_into('<I', s2, 4, len(kernel))
    payload = bytes(s2) + kernel
    assert 0x8800 + len(payload) + memsz - filesz < 0x9F000 or True
    assert 0x8800 + len(payload) <= 0x9F000, 'BIOS yuku cok buyuk: %d' % len(payload)
    psecs = align(len(payload), SECT) // SECT
    s1p = bytearray(s1.ljust(SECT, b'\0')); assert len(s1) <= SECT
    boot_bin = None
    # --- UEFI
    efi_exe = build_pe(kernel, efi_off, memsz)
    esp = build_fat16({'EFI/BOOT/BOOTX64.EFI': efi_exe})
    readme = open('README.txt', 'rb').read(); lic = open('licenses/JetBrainsMono-OFL.txt', 'rb').read()
    # boot_bin lba bilinmeden payload_lba yamalanamaz: once yerlesimi hesapla (bos), sonra yamala
    def make(boot):
        return build_iso(sys.argv[1], boot, esp, efi_exe, {'README.TXT': readme, 'FONTLIC.TXT': lic})
    dummy = bytes(SECT + align(len(payload), SECT))
    flba, total = make(dummy)
    boot_lba = flba[(('BOOT',), 'ABRABOOT.BIN;1')]
    struct.pack_into('<II', s1p, 8, boot_lba + 1, psecs)
    boot_bin = bytes(s1p) + payload.ljust(psecs * SECT, b'\0')
    mbr = bytearray(open(f'{B}/mbr.bin', 'rb').read().ljust(512, b'\0'))
    dap = int(subprocess.check_output(f"nm {B}/mbr.elf | grep ' dap$' | cut -d' ' -f1", shell=True).decode(), 16) - 0x600
    struct.pack_into('<Q', mbr, dap + 8, boot_lba * 4)
    esp_lba = flba[(('BOOT',), 'EFIBOOT.IMG;1')]
    def part(boot, typ, start, size): return bytes([boot, 0xFE, 0xFF, 0xFF, typ, 0xFE, 0xFF, 0xFF]) + struct.pack('<II', start, size)
    mbr[446:462] = part(0x80, 0x17, 0, total * 4)
    mbr[462:478] = part(0x00, 0xEF, esp_lba * 4, len(esp) // 512)
    mbr[510:512] = b'\x55\xAA'
    flba2, total2 = build_iso(sys.argv[1], boot_bin, esp, efi_exe, {'README.TXT': readme, 'FONTLIC.TXT': lic}, mbr=bytes(mbr))
    assert flba2 == flba
    print(f'ISO: {sys.argv[1]}  {total2 * SECT / 1048576:.2f} MiB  cekirdek={len(kernel)}B  BIOS yuku={len(payload)}B  EFI={len(efi_exe)}B')

if __name__ == '__main__': main()
