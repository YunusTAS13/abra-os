// ABRA OS - USB UHCI (Intel PIIX3/PIIX4) denetleyicisi + HID boot klavye/fare surucusu.
// BIOS yolunda PS/2'ye ek olarak USB klavye ve fareyi okur (yoklama tabanli, kesmesiz).
#include "kdefs.h"

// ---- seri hata ayiklama (kapali) ----
#define USBDBG 0
static void o8(uint16_t p, uint8_t v) { asm volatile("outb %0,%1" ::"a"(v), "Nd"(p)); }
#if USBDBG
static void udbg(const char *s) {
    for (; *s; s++) o8(0x3F8, (uint8_t)*s);
}
static void udbg2(const char *tag, int v) {
    char b[24]; int n = 0; unsigned u = v < 0 ? (unsigned)(-v) : (unsigned)v;
    udbg(tag); udbg("=");
    if (v < 0) udbg("-");
    do { b[n++] = (char)('0' + u % 10); u /= 10; } while (u);
    while (n) o8(0x3F8, (uint8_t)b[--n]);
    udbg(" ");
}
#else
static void udbg(const char *s) { (void)s; }
static void udbg2(const char *t, int v) { (void)t; (void)v; }
#endif

static inline void o16(uint16_t p, uint16_t v) { asm volatile("outw %0,%1" ::"a"(v), "Nd"(p)); }
static inline uint16_t i16(uint16_t p) { uint16_t v; asm volatile("inw %1,%0" : "=a"(v) : "Nd"(p)); return v; }
static inline void o32(uint16_t p, uint32_t v) { asm volatile("outl %0,%1" ::"a"(v), "Nd"(p)); }
static inline uint32_t i32(uint16_t p) { uint32_t v; asm volatile("inl %1,%0" : "=a"(v) : "Nd"(p)); return v; }

// ---- PCI yapilandirma alani (bus 0) ----
static uint32_t pci_rd(int dev, int fn, int off) {
    o32(0xCF8, 0x80000000u | ((uint32_t)dev << 11) | ((uint32_t)fn << 8) | (uint32_t)(off & 0xFC));
    return i32(0xCFC);
}
static void pci_wr(int dev, int fn, int off, uint32_t v) {
    o32(0xCF8, 0x80000000u | ((uint32_t)dev << 11) | ((uint32_t)fn << 8) | (uint32_t)(off & 0xFC));
    o32(0xCFC, v);
}

// ---- UHCI kayit ofsetleri ----
#define U_CMD 0x00
#define U_STS 0x02
#define U_INTR 0x04
#define U_FRNUM 0x06
#define U_FLBASE 0x08
#define U_PORT1 0x10

static uint16_t uio;                 // UHCI I/O taban portu
static int usb_ok;
static void udelay(uint32_t ms) { uint64_t t0 = plat_ms(); while (plat_ms() - t0 < ms) asm volatile("pause"); }

// ---- DMA yapilari (kimlik eslemeli: sanal = fiziksel) ----
typedef struct __attribute__((packed, aligned(16))) { uint32_t link, status, token, buffer; } Td;
typedef struct __attribute__((packed, aligned(16))) { uint32_t link, element, pad0, pad1; } Qh;

#define PID_IN 0x69u
#define PID_OUT 0xE1u
#define PID_SETUP 0x2Du
#define TD_ACTIVE (1u << 23)
#define TD_IOC (1u << 24)
#define TD_LS (1u << 26)
#define TD_SPD (1u << 29)
#define TD_ERRS (3u << 27)
#define TD_ERRBITS ((1u << 22) | (1u << 21) | (1u << 20) | (1u << 18) | (1u << 17))
#define L_TERM 1u
#define L_QH(a) (((uint32_t)(uintptr_t)(a)) | 2u)

#define MAX_USB 4

static uint32_t usb_fl[1024] __attribute__((aligned(4096)));
static Qh qh_ctl __attribute__((aligned(16)));
static Qh qh_int[MAX_USB] __attribute__((aligned(16)));
static Td ctl_td[12] __attribute__((aligned(16)));
static Td int_td[MAX_USB] __attribute__((aligned(16)));
static uint8_t ctl_setup[8] __attribute__((aligned(16)));
static uint8_t ctl_data[320] __attribute__((aligned(16)));
static uint8_t int_buf[MAX_USB][16] __attribute__((aligned(16)));
static uint8_t enum_buf[320] __attribute__((aligned(16)));

typedef struct {
    int present, kind;               // kind: 1 = klavye, 2 = fare
    int addr, ep, maxp, lowspd;
    uint8_t toggle, prev_mod, prev_keys[6];
} UsbDev;
static UsbDev devs[MAX_USB];
static int usb_n, usb_kbd, usb_mouse;

int usb_kbd_present(void) { return usb_kbd; }
int usb_mouse_present(void) { return usb_mouse; }

static uint32_t td_token(int addr, int ep, int toggle, int len, uint32_t pid) {
    return pid | ((uint32_t)addr << 8) | ((uint32_t)ep << 15) | ((uint32_t)(toggle & 1) << 19) |
           ((((uint32_t)len - 1u) & 0x7FFu) << 21);
}
static int td_actlen(uint32_t st) { return (int)((st + 1u) & 0x7FFu); }

// ---- kontrol aktarimi (SETUP + istege bagli veri + STATUS) ----
static int usb_ctl(int addr, int lowspd, int epmax, const uint8_t *setup, int len, int in, uint8_t *out) {
    uint32_t base = (lowspd ? TD_LS : 0u) | TD_ERRS;
    udbg2("ctl", addr * 1000 + (in ? 500 : 0) + len);
    int i, ntd = 0;
    for (i = 0; i < 8; i++) ctl_setup[i] = setup[i];
    if (len > 0 && !in && out) for (i = 0; i < len && i < (int)sizeof ctl_data; i++) ctl_data[i] = out[i];
    if (len > 128) len = 128;
    if (epmax < 8) epmax = 8; if (epmax > 64) epmax = 64;
    // SETUP
    ctl_td[ntd].status = TD_ACTIVE | base;
    ctl_td[ntd].token = td_token(addr, 0, 0, 8, PID_SETUP);
    ctl_td[ntd].buffer = (uint32_t)(uintptr_t)ctl_setup;
    ntd++;
    // VERI
    int off = 0, tg = 1;
    while (off < len) {
        int c = len - off; if (c > epmax) c = epmax;
        ctl_td[ntd].status = TD_ACTIVE | base;
        ctl_td[ntd].token = td_token(addr, 0, tg, c, in ? PID_IN : PID_OUT);
        ctl_td[ntd].buffer = (uint32_t)(uintptr_t)(ctl_data + off);
        tg ^= 1; off += c; ntd++;
    }
    // STATUS (veri yonunun tersi, Data1, sifir uzunluk)
    ctl_td[ntd].status = TD_ACTIVE | base | TD_IOC;
    ctl_td[ntd].token = td_token(addr, 0, 1, 0, (len > 0 && in) ? PID_OUT : PID_IN);
    ctl_td[ntd].buffer = 0;
    ntd++;
    for (i = 0; i < ntd; i++) ctl_td[i].link = (i + 1 < ntd) ? (uint32_t)(uintptr_t)&ctl_td[i + 1] : L_TERM;
    asm volatile("mfence" ::: "memory");
    qh_ctl.element = (uint32_t)(uintptr_t)&ctl_td[0];
    asm volatile("mfence" ::: "memory");
    uint64_t t0 = plat_ms();
    while ((ctl_td[ntd - 1].status & TD_ACTIVE) && plat_ms() - t0 < 300) asm volatile("pause");
    asm volatile("mfence" ::: "memory");
    int done = !(ctl_td[ntd - 1].status & TD_ACTIVE);
    qh_ctl.element = L_TERM;
    asm volatile("mfence" ::: "memory");
    for (i = 0; i < ntd; i++) ctl_td[i].status &= ~TD_ACTIVE;
    udbg2("st", (int)(ctl_td[ntd - 1].status & 0x7FF) | (done ? 0 : 0x10000));
    for (i = 0; i < ntd; i++) if (ctl_td[i].status & TD_ERRBITS) { udbg2("err", i); udbg2("es", (int)ctl_td[i].status); return -2; }
    if (!done) return -1;
    int got = 0;
    if (in) {
        for (i = 1; i < ntd - 1; i++) got += td_actlen(ctl_td[i].status);
        if (out) { int cp = got < (int)sizeof ctl_data ? got : (int)sizeof ctl_data; for (i = 0; i < cp; i++) out[i] = ctl_data[i]; }
    }
    return got;
}
static int usb_setup8(int addr, int lowspd, int epmax, uint8_t rt, uint8_t req, uint16_t val, uint16_t idx, uint16_t wlen) {
    uint8_t s[8] = {rt, req, (uint8_t)val, (uint8_t)(val >> 8), (uint8_t)idx, (uint8_t)(idx >> 8), (uint8_t)wlen, (uint8_t)(wlen >> 8)};
    return usb_ctl(addr, lowspd, epmax, s, 0, 0, 0);
}

// ---- kesme (interrupt IN) ucu ----
static void arm_int(int i, int toggle) {
    UsbDev *d = &devs[i];
    Td *t = &int_td[i];
    t->link = L_TERM;
    t->status = TD_ACTIVE | TD_IOC | TD_SPD | TD_ERRS | (d->lowspd ? TD_LS : 0u);
    t->token = td_token(d->addr, d->ep, toggle, d->maxp, PID_IN);
    t->buffer = (uint32_t)(uintptr_t)int_buf[i];
    d->toggle = (uint8_t)(toggle & 1);
    asm volatile("mfence" ::: "memory");
    qh_int[i].element = (uint32_t)(uintptr_t)t;
    asm volatile("mfence" ::: "memory");
}

static int usb_enum_dev(int lowspd, int depth, int *next_addr);

// ---- hub (sinif 9): yuvalardaki cihazlari bul, guc ver, resetle, numaralandir ----
static int usb_hub_req(int addr, int lowspd, int epmax, uint8_t rt, uint8_t req, uint16_t val, uint16_t idx, uint16_t len, uint8_t *buf) {
    uint8_t s[8] = {rt, req, (uint8_t)val, (uint8_t)(val >> 8), (uint8_t)idx, (uint8_t)(idx >> 8), (uint8_t)len, (uint8_t)(len >> 8)};
    return usb_ctl(addr, lowspd, epmax, s, len, (rt & 0x80) ? 1 : 0, buf);
}
static int usb_hub_setup(int addr, int lowspd, int epmax, int depth, int *next_addr) {
    uint8_t hd[16];
    int r = usb_hub_req(addr, lowspd, epmax, 0xA0, 6, 0x2900, 0, 9, hd);
    udbg2("hubd", r);
    if (r < 9) return -1;
    int nports = hd[2] & 0x0F;
    if (nports < 1) nports = 1;
    if (nports > 8) nports = 8;
    udbg2("nports", nports);
    for (int p = 1; p <= nports; p++) usb_hub_req(addr, lowspd, epmax, 0x23, 3, 8, (uint16_t)p, 0, 0);   // PORT_POWER
    udelay(120);
    int found = 0;
    for (int p = 1; p <= nports; p++) {
        uint8_t st[4];
        if (usb_hub_req(addr, lowspd, epmax, 0xA3, 0, 0, (uint16_t)p, 4, st) < 4) continue;
        uint16_t ps = (uint16_t)(st[0] | (st[1] << 8));
        udbg2("hps", ps);
        for (int f = 16; f <= 20; f++) if (ps & (1u << f)) usb_hub_req(addr, lowspd, epmax, 0x23, 1, (uint16_t)f, (uint16_t)p, 0, 0);   // degisimleri temizle
        if (!(ps & 1u)) continue;
        usb_hub_req(addr, lowspd, epmax, 0x23, 3, 4, (uint16_t)p, 0, 0);   // PORT_RESET
        uint64_t t0 = plat_ms(); uint16_t s2 = ps;
        do {
            udelay(5);
            if (usb_hub_req(addr, lowspd, epmax, 0xA3, 0, 0, (uint16_t)p, 4, st) < 4) break;
            s2 = (uint16_t)(st[0] | (st[1] << 8));
        } while ((s2 & 0x10u) && plat_ms() - t0 < 200);
        if (s2 & 0x10u) { udbg("hub_rst_to\n"); continue; }
        usb_hub_req(addr, lowspd, epmax, 0x23, 1, 20, (uint16_t)p, 0, 0);  // C_RESET
        if (!(s2 & 2u)) { udbg("hub_noen\n"); continue; }
        udbg2("hcon", s2);
        found = 1;
        usb_enum_dev((s2 & 0x0200u) ? 1 : 0, depth + 1, next_addr);
    }
    return found ? 0 : -1;
}

static int usb_enum_dev(int lowspd, int depth, int *next_addr) {
    // 1) adres 0'da ilk 8 bayt device descriptor (bMaxPacketSize0 icin)
    uint8_t s[8] = {0x80, 6, 0x00, 0x01, 0, 0, 8, 0};
    int r = usb_ctl(0, lowspd, 8, s, 8, 1, enum_buf);
    if (r < 8) { udbg("f:dev8\n"); return -1; }
    int epmax = enum_buf[7];
    if (epmax != 8 && epmax != 16 && epmax != 32 && epmax != 64) epmax = 8;

    // 2) adres ata
    int addr = (*next_addr)++; if (addr > 127) return -1;
    if (usb_setup8(0, lowspd, epmax, 0x00, 5, (uint16_t)addr, 0, 0) < 0) { udbg("f:addr\n"); return -1; }
    udelay(3);

    // 3) tam device descriptor
    s[6] = 18; s[7] = 0;
    r = usb_ctl(addr, lowspd, epmax, s, 18, 1, enum_buf);
    if (r < 18) { udbg("f:dev\n"); return -1; }

    // 4) konfigurasyon descriptor'u (once 9 bayt, sonra tamami)
    s[2] = 0x00; s[3] = 0x02; s[6] = 9; s[7] = 0;
    r = usb_ctl(addr, lowspd, epmax, s, 9, 1, enum_buf);
    if (r < 9) { udbg("f:cfg9\n"); return -1; }
    int tot = enum_buf[2] | (enum_buf[3] << 8);
    if (tot < 9) return -1;
    if (tot > 128) tot = 128;
    s[6] = (uint8_t)tot; s[7] = (uint8_t)(tot >> 8);
    r = usb_ctl(addr, lowspd, epmax, s, tot, 1, enum_buf);
    if (r < 9) { udbg("f:cfg\n"); return -1; }
    int cfgval = enum_buf[5];

    // 5) arayuzu incele: HID boot (sinif 3, altsinif 1, protokol 1/2) veya hub (sinif 9)
    int cls = 0, proto = 0, ep = 0, maxp = 0, iface = 0;
    for (int p = 0; p + 2 <= r;) {
        int bl = enum_buf[p], ty = enum_buf[p + 1];
        if (bl < 2) break;
        if (ty == 4) {
            if (p + 9 <= r) {
                if (enum_buf[p + 5] == 3 && enum_buf[p + 6] == 1 && (enum_buf[p + 7] == 1 || enum_buf[p + 7] == 2)) {
                    cls = 3; proto = enum_buf[p + 7]; iface = enum_buf[p + 2];
                } else if (enum_buf[p + 5] == 9) cls = 9;
                else cls = 0;
            }
        } else if (ty == 5 && cls == 3) {
            if (p + 7 <= r) {
                ep = enum_buf[p + 2] & 0x0F;
                maxp = (enum_buf[p + 4] | (enum_buf[p + 5] << 8)) & 0x7FF;
                if (maxp > 16) maxp = 16;
                if (maxp < 3) maxp = 3;
            }
            break;
        }
        p += bl;
    }
    udbg2("cls", cls); udbg2("proto", proto); udbg2("ep", ep); udbg2("maxp", maxp);

    if (cls == 9 && depth < 2) {
        if (usb_setup8(addr, lowspd, epmax, 0x00, 9, (uint16_t)cfgval, 0, 0) < 0) { udbg("f:setcfg\n"); return -1; }
        udelay(20);
        return usb_hub_setup(addr, lowspd, epmax, depth, next_addr);
    }
    if ((proto != 1 && proto != 2) || !ep) { udbg("f:proto\n"); return -1; }

    // 6) konfigurasyonu sec, HID boot protokolu + idle
    if (usb_setup8(addr, lowspd, epmax, 0x00, 9, (uint16_t)cfgval, 0, 0) < 0) { udbg("f:setcfg\n"); return -1; }
    usb_setup8(addr, lowspd, epmax, 0x21, 0x0B, 0, (uint16_t)iface, 0);   // SET_PROTOCOL = boot
    usb_setup8(addr, lowspd, epmax, 0x21, 0x0A, 0, (uint16_t)iface, 0);   // SET_IDLE = 0

    // 7) kaydet ve ilk kesme TD'sini kur
    if (usb_n >= MAX_USB) return -1;
    int i = usb_n++;
    UsbDev *d = &devs[i];
    memset(d, 0, sizeof *d);
    d->present = 1; d->kind = proto; d->addr = addr; d->ep = ep; d->maxp = maxp; d->lowspd = lowspd;
    if (proto == 1) usb_kbd++; else usb_mouse++;
    arm_int(i, 0);
    return 0;
}

static int usb_enum_port(int port, int *next_addr) {
    int reg = U_PORT1 + port * 2;
    uint16_t ps = i16(uio + reg);
    o16(uio + reg, (uint16_t)((ps & 0x0001u) | 0x0200u));      // port reset baslat
    udelay(25);
    ps = i16(uio + reg);
    o16(uio + reg, (uint16_t)((ps & 0x0100u) | 0x0004u));      // reset bitir, portu etkinlestir (LSDA korunur)
    udelay(5);
    ps = i16(uio + reg);
    udbg2("rps", ps);
    if (!(ps & 0x0004u)) { udbg("f:port\n"); return -1; }      // port etkinlesmedi
    return usb_enum_dev((ps & 0x0100u) ? 1 : 0, 0, next_addr);
}

// ---- HID usage -> PS/2 set 1 scancode (plat.c'deki mevcut tus tablolarini yeniden kullanir) ----
static int hid_map(uint8_t u, int *ext) {
    *ext = 0;
    if (u >= 0x04 && u <= 0x1D) {
        static const uint8_t sc[26] = {0x1E, 0x30, 0x2E, 0x20, 0x12, 0x21, 0x22, 0x23, 0x17, 0x24, 0x25, 0x26, 0x32,
                                       0x31, 0x18, 0x19, 0x10, 0x13, 0x1F, 0x14, 0x16, 0x2F, 0x11, 0x2D, 0x15, 0x2C};
        return sc[u - 0x04];
    }
    if (u >= 0x1E && u <= 0x27) {
        static const uint8_t d[10] = {0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A, 0x0B};
        return d[u - 0x1E];
    }
    switch (u) {
    case 0x28: return 0x1C; case 0x29: return 0x01; case 0x2A: return 0x0E; case 0x2B: return 0x0F; case 0x2C: return 0x39;
    case 0x2D: return 0x0C; case 0x2E: return 0x0D; case 0x2F: return 0x1A; case 0x30: return 0x1B; case 0x31: return 0x2B;
    case 0x33: return 0x27; case 0x34: return 0x28; case 0x35: return 0x29; case 0x36: return 0x33; case 0x37: return 0x34;
    case 0x38: return 0x35; case 0x39: return 0x3A;
    case 0x3A: case 0x3B: case 0x3C: case 0x3D: case 0x3E: case 0x3F: case 0x40: case 0x41: case 0x42: case 0x43:
        return 0x3B + (u - 0x3A);
    case 0x44: return 0x57; case 0x45: return 0x58; case 0x47: return 0x46;
    case 0x49: *ext = 1; return 0x52; case 0x4A: *ext = 1; return 0x47; case 0x4B: *ext = 1; return 0x49;
    case 0x4C: *ext = 1; return 0x53; case 0x4D: *ext = 1; return 0x4F; case 0x4E: *ext = 1; return 0x51;
    case 0x4F: *ext = 1; return 0x4D; case 0x50: *ext = 1; return 0x4B; case 0x51: *ext = 1; return 0x50;
    case 0x52: *ext = 1; return 0x48; case 0x53: return 0x45;
    case 0x54: *ext = 1; return 0x35; case 0x55: return 0x37; case 0x56: return 0x4A; case 0x57: return 0x4E;
    case 0x58: *ext = 1; return 0x1C;
    case 0x59: return 0x4F; case 0x5A: return 0x50; case 0x5B: return 0x51; case 0x5C: return 0x4B; case 0x5D: return 0x4C;
    case 0x5E: return 0x4D; case 0x5F: return 0x47; case 0x60: return 0x48; case 0x61: return 0x49; case 0x62: return 0x52;
    case 0x63: return 0x53; case 0x64: return 0x56;
    }
    return 0;
}
static void usb_emit(int ext, int sc, int release) {
    if (!sc) return;
    if (ext) plat_usb_sc(0xE0);
    plat_usb_sc((uint8_t)(sc | (release ? 0x80 : 0)));
}
static void kbd_mods(UsbDev *d, uint8_t m) {
    uint8_t diff = (uint8_t)(m ^ d->prev_mod);
    if (diff & 0x01) usb_emit(0, 0x1D, !(m & 0x01));   // sol Ctrl
    if (diff & 0x02) usb_emit(0, 0x2A, !(m & 0x02));   // sol Shift
    if (diff & 0x04) usb_emit(0, 0x38, !(m & 0x04));   // sol Alt
    if (diff & 0x10) usb_emit(1, 0x1D, !(m & 0x10));   // sag Ctrl
    if (diff & 0x20) usb_emit(0, 0x36, !(m & 0x20));   // sag Shift
    if (diff & 0x40) usb_emit(1, 0x38, !(m & 0x40));   // sag Alt (AltGr)
    d->prev_mod = m;
}
static void hid_kbd(UsbDev *d, const uint8_t *r, int n) {
    uint8_t cur[6];
    kbd_mods(d, r[0]);
    for (int i = 0; i < 6; i++) cur[i] = (i + 2 < n) ? r[i + 2] : 0;
    // birakilan tuslar
    for (int i = 0; i < 6; i++) {
        uint8_t k = d->prev_keys[i]; if (!k || k == 1) continue;
        int found = 0; for (int j = 0; j < 6; j++) if (cur[j] == k) { found = 1; break; }
        if (!found) { int ext; int sc = hid_map(k, &ext); usb_emit(ext, sc, 1); }
    }
    // yeni basilan tuslar (rollover = 1 hepsini gecersiz kilar)
    if (cur[0] != 1) for (int i = 0; i < 6; i++) {
        uint8_t k = cur[i]; if (!k || k == 1) continue;
        int dup = 0; for (int j = 0; j < i; j++) if (cur[j] == k) { dup = 1; break; }
        if (dup) continue;
        int was = 0; for (int j = 0; j < 6; j++) if (d->prev_keys[j] == k && k != 1) { was = 1; break; }
        if (!was) { int ext; int sc = hid_map(k, &ext); usb_emit(ext, sc, 0); }
    }
    for (int i = 0; i < 6; i++) d->prev_keys[i] = cur[i];
}
static void hid_mouse(const uint8_t *r, int n) {
    if (n < 3) return;
    int dx = (int8_t)r[1], dy = (int8_t)r[2], btn = r[0] & 7, wh = 0;
    if (n >= 4) { wh = r[3] & 0x0F; if (wh & 8) wh -= 16; }
    plat_usb_mouse(dx, dy, btn, wh);
}

void usb_init(void) {
    usb_ok = 0; usb_n = 0; usb_kbd = 0; usb_mouse = 0;
    memset(devs, 0, sizeof devs);
    int found = 0;
    for (int d = 0; d < 32 && !found; d++) {
        for (int f = 0; f < 8; f++) {
            uint32_t id = pci_rd(d, f, 0x00);
            if (id == 0xFFFFFFFFu) { if (f == 0) break; continue; }
            uint32_t cc = pci_rd(d, f, 0x08);
            if ((cc >> 8) == 0x0C0300u) {
                uint32_t bar = pci_rd(d, f, 0x20);                 // BAR4
                udbg2("bar", (int)bar);
                if (bar & 1u) { uio = (uint16_t)(bar & ~3u); pci_wr(d, f, 0x04, pci_rd(d, f, 0x04) | 0x0005u); found = 1; }
                break;
            }
            uint32_t hdr = pci_rd(d, f, 0x0C);
            if (f == 0 && !(hdr & 0x00800000u)) break;              // tek islevli aygit
        }
    }
    udbg2("pci", found ? uio : -1);
    if (!found || uio == 0 || uio == 0xFFF0) return;

    o16(uio + U_CMD, 0x0000);
    udelay(2);
    o16(uio + U_CMD, 0x0002);                                   // HCRESET
    for (int i = 0; i < 100 && (i16(uio + U_CMD) & 0x0002); i++) udelay(1);
    udelay(2);

    qh_ctl.element = L_TERM;
    for (int i = 0; i < MAX_USB; i++) { qh_int[i].element = L_TERM; qh_int[i].link = (i + 1 < MAX_USB) ? L_QH(&qh_int[i + 1]) : L_TERM; }
    qh_ctl.link = L_QH(&qh_int[0]);
    for (int i = 0; i < 1024; i++) usb_fl[i] = L_QH(&qh_ctl);
    asm volatile("mfence" ::: "memory");
    o32(uio + U_FLBASE, (uint32_t)(uintptr_t)usb_fl);
    o16(uio + U_STS, 0x003F);                                   // durum bitlerini temizle
    o16(uio + U_INTR, 0x0000);
    o16(uio + U_CMD, 0x00C1);                                   // RS | CF | MAXP64
    udelay(10);
    usb_ok = 1;

    int next_addr = 1;
    for (int p = 0; p < 2; p++) {
        uint16_t ps = i16(uio + U_PORT1 + p * 2);
        udbg2("port", p); udbg2("ps", ps);
        if (!(ps & 0x0001u)) continue;
        int r = usb_enum_port(p, &next_addr);
        udbg2("enum", r);
    }
    udbg2("kbd", usb_kbd); udbg2("mouse", usb_mouse); udbg("done\n");
}

void usb_poll(void) {
    if (!usb_ok) return;
    for (int i = 0; i < usb_n; i++) {
        UsbDev *d = &devs[i];
        if (!d->present) continue;
        Td *t = &int_td[i];
        uint32_t st = t->status;
        if (st & TD_ACTIVE) {
            // QH element isaretcisi bizim arm etmemizi ezdi mi? (denetleyici cerceve sonu geri yazimi)
            if (qh_int[i].element != (uint32_t)(uintptr_t)t) {
                asm volatile("mfence" ::: "memory");
                qh_int[i].element = (uint32_t)(uintptr_t)t;
                asm volatile("mfence" ::: "memory");
            }
            continue;
        }
        asm volatile("mfence" ::: "memory");
        int n = td_actlen(st), err = (st & TD_ERRBITS) != 0;
        qh_int[i].element = L_TERM;
        if (!err && n > 0 && n <= d->maxp && n <= (int)sizeof int_buf[i]) {
            if (d->kind == 1) hid_kbd(d, int_buf[i], n);
            else hid_mouse(int_buf[i], n);
        }
        int tg = d->toggle;
        if (!err) tg ^= 1;
        arm_int(i, tg);
    }
}
