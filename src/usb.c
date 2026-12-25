// ABRA OS - USB: UHCI (Intel PIIX3/PIIX4, eski PC'ler) + xHCI (modern PC'ler).
// BIOS yolunda PS/2'ye ek olarak USB klavye ve fareyi okur (yoklama tabanli, kesmesiz).
// Sicak takma: kok portlar yoklanir; cihaz takilinca/cikarilinca yeniden taranir.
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
static inline void mbar(void) { asm volatile("mfence" ::: "memory"); }
static void udelay(uint32_t ms) { uint64_t t0 = plat_ms(); while (plat_ms() - t0 < ms) asm volatile("pause"); }

#define MAX_USB 4
static int usb_kbd, usb_mouse;
static int uh_ok, xh_ok;

int usb_kbd_present(void) { return usb_kbd > 0; }
int usb_mouse_present(void) { return usb_mouse > 0; }

void usb_info(char *out, int n) {
    if (!out || n <= 0) return;
    if (!uh_ok && !xh_ok) { ksnprintf(out, (size_t)n, "USB: denetleyici yok (PS/2)"); return; }
    char c[24]; int k = 0;
    if (uh_ok) { c[k++] = 'U'; c[k++] = 'H'; c[k++] = 'C'; c[k++] = 'I'; }
    if (xh_ok) { if (k) c[k++] = '+'; c[k++] = 'x'; c[k++] = 'H'; c[k++] = 'C'; c[k++] = 'I'; }
    c[k] = 0;
    ksnprintf(out, (size_t)n, "USB: %s | klavye %d, fare %d", c, usb_kbd, usb_mouse);
}

// ---- PCI sinif taramasi (net.c'deki pci_read32/pci_write32 kullanilir) ----
static int pci_class_find(uint32_t classcode, int *ob, int *od, int *of) {
    for (int b = 0; b < 8; b++) {
        for (int d = 0; d < 32; d++) {
            for (int f = 0; f < 8; f++) {
                uint32_t id = pci_read32(b, d, f, 0x00);
                if (id == 0xFFFFFFFFu) { if (f == 0) break; continue; }
                if ((pci_read32(b, d, f, 0x08) >> 8) == classcode) { *ob = b; *od = d; *of = f; return 1; }
                if (f == 0 && !(pci_read32(b, d, f, 0x0C) & 0x00800000u)) break;  // tek islevli
            }
        }
    }
    return 0;
}

// ---- HID: ortak rapor isleyicileri (hem UHCI hem xHCI kullanir) ----
typedef struct { uint8_t prev_mod, prev_keys[6]; } HidState;

// HID usage -> PS/2 set 1 scancode (plat.c'deki mevcut tus tablolarini yeniden kullanir)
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
static void kbd_mods(HidState *h, uint8_t m) {
    uint8_t diff = (uint8_t)(m ^ h->prev_mod);
    if (diff & 0x01) usb_emit(0, 0x1D, !(m & 0x01));   // sol Ctrl
    if (diff & 0x02) usb_emit(0, 0x2A, !(m & 0x02));   // sol Shift
    if (diff & 0x04) usb_emit(0, 0x38, !(m & 0x04));   // sol Alt
    if (diff & 0x10) usb_emit(1, 0x1D, !(m & 0x10));   // sag Ctrl
    if (diff & 0x20) usb_emit(0, 0x36, !(m & 0x20));   // sag Shift
    if (diff & 0x40) usb_emit(1, 0x38, !(m & 0x40));   // sag Alt (AltGr)
    h->prev_mod = m;
}
static void hid_kbd(HidState *h, const uint8_t *r, int n) {
    if (n < 1) return;
    uint8_t cur[6];
    kbd_mods(h, r[0]);
    for (int i = 0; i < 6; i++) cur[i] = (i + 2 < n) ? r[i + 2] : 0;
    // birakilan tuslar
    for (int i = 0; i < 6; i++) {
        uint8_t k = h->prev_keys[i]; if (!k || k == 1) continue;
        int found = 0; for (int j = 0; j < 6; j++) if (cur[j] == k) { found = 1; break; }
        if (!found) { int ext; int sc = hid_map(k, &ext); usb_emit(ext, sc, 1); }
    }
    // yeni basilan tuslar (rollover = 1 hepsini gecersiz kilar)
    if (cur[0] != 1) for (int i = 0; i < 6; i++) {
        uint8_t k = cur[i]; if (!k || k == 1) continue;
        int dup = 0; for (int j = 0; j < i; j++) if (cur[j] == k) { dup = 1; break; }
        if (dup) continue;
        int was = 0; for (int j = 0; j < 6; j++) if (h->prev_keys[j] == k && k != 1) { was = 1; break; }
        if (!was) { int ext; int sc = hid_map(k, &ext); usb_emit(ext, sc, 0); }
    }
    for (int i = 0; i < 6; i++) h->prev_keys[i] = cur[i];
}
static void hid_mouse(const uint8_t *r, int n) {
    if (n < 3) return;
    int dx = (int8_t)r[1], dy = (int8_t)r[2], btn = r[0] & 7, wh = 0;
    if (n >= 4) { wh = r[3] & 0x0F; if (wh & 8) wh -= 16; }
    plat_usb_mouse(dx, dy, btn, wh);
}

// Yapilandirma tanimlayicisindan arayuzu coz: proto 1=klavye, 2=fare, 9=hub, 0=desteklenmeyen.
static void usb_parse_cfg(const uint8_t *b, int r, int *proto, int *ep, int *maxp, int *iface) {
    int hub = 0, hidproto = 0, e = 0, mp = 0, ifc = 0;
    for (int p = 0; p + 2 <= r;) {
        int bl = b[p], ty = b[p + 1];
        if (bl < 2) break;
        if (ty == 4 && p + 9 <= r) {
            int c = b[p + 5], s = b[p + 6], pr = b[p + 7];
            if (c == 3 && s == 1 && (pr == 1 || pr == 2)) { hidproto = pr; ifc = b[p + 2]; }
            else if (c == 9) hub = 1;
        } else if (ty == 5 && hidproto && !e && p + 7 <= r && (b[p + 2] & 0x80)) {
            e = b[p + 2] & 0x0F;
            mp = (b[p + 4] | (b[p + 5] << 8)) & 0x7FF;
            if (mp > 16) mp = 16;
            if (mp < 3) mp = 3;
        }
        p += bl;
    }
    *proto = hub ? 9 : hidproto; *ep = e; *maxp = mp; *iface = ifc;
}

// =====================================================================
// UHCI (Intel PIIX3/PIIX4 - eski BIOS PC'leri ve QEMU i440fx)
// =====================================================================
#define U_CMD 0x00
#define U_STS 0x02
#define U_INTR 0x04
#define U_FRNUM 0x06
#define U_FLBASE 0x08
#define U_PORT1 0x10

static uint16_t uio;                 // UHCI I/O taban portu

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
    int addr, ep, maxp, lowspd, root_port;
    uint8_t toggle;
    HidState hid;
} UhDev;
static UhDev udev[MAX_USB];
static int uh_owner[2], uh_fail[2];
static uint8_t uh_addr_port[128];   // adres -> kok port + 1 (hub'lar dahil; cakismayi onler)
static uint64_t uh_next_scan;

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
    mbar();
    qh_ctl.element = (uint32_t)(uintptr_t)&ctl_td[0];
    mbar();
    uint64_t t0 = plat_ms();
    while ((ctl_td[ntd - 1].status & TD_ACTIVE) && plat_ms() - t0 < 300) asm volatile("pause");
    mbar();
    int done = !(ctl_td[ntd - 1].status & TD_ACTIVE);
    qh_ctl.element = L_TERM;
    mbar();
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
static void uh_arm_int(int i, int toggle) {
    UhDev *d = &udev[i];
    Td *t = &int_td[i];
    t->link = L_TERM;
    t->status = TD_ACTIVE | TD_IOC | TD_SPD | TD_ERRS | (d->lowspd ? TD_LS : 0u);
    t->token = td_token(d->addr, d->ep, toggle, d->maxp, PID_IN);
    t->buffer = (uint32_t)(uintptr_t)int_buf[i];
    d->toggle = (uint8_t)(toggle & 1);
    mbar();
    qh_int[i].element = (uint32_t)(uintptr_t)t;
    mbar();
}

static int uh_alloc_addr(void) {
    for (int a = 1; a <= 127; a++) if (!uh_addr_port[a]) return a;
    return -1;
}
static int uh_alloc_slot(void) {
    for (int i = 0; i < MAX_USB; i++) if (!udev[i].present) return i;
    return -1;
}

// ---- hub (sinif 9): yuvalardaki cihazlari bul, guc ver, resetle, numaralandir ----
static int usb_enum_dev(int lowspd, int depth, int root_port);

static int usb_hub_req(int addr, int lowspd, int epmax, uint8_t rt, uint8_t req, uint16_t val, uint16_t idx, uint16_t len, uint8_t *buf) {
    uint8_t s[8] = {rt, req, (uint8_t)val, (uint8_t)(val >> 8), (uint8_t)idx, (uint8_t)(idx >> 8), (uint8_t)len, (uint8_t)(len >> 8)};
    return usb_ctl(addr, lowspd, epmax, s, len, (rt & 0x80) ? 1 : 0, buf);
}
static void usb_hub_setup(int addr, int lowspd, int epmax, int depth, int root_port) {
    uint8_t hd[16];
    int r = usb_hub_req(addr, lowspd, epmax, 0xA0, 6, 0x2900, 0, 9, hd);
    udbg2("hubd", r);
    if (r < 9) return;
    int nports = hd[2] & 0x0F;
    if (nports < 1) nports = 1;
    if (nports > 8) nports = 8;
    udbg2("nports", nports);
    for (int p = 1; p <= nports; p++) usb_hub_req(addr, lowspd, epmax, 0x23, 3, 8, (uint16_t)p, 0, 0);   // PORT_POWER
    udelay(120);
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
        usb_enum_dev((s2 & 0x0200u) ? 1 : 0, depth + 1, root_port);
    }
}

static int usb_enum_dev(int lowspd, int depth, int root_port) {
    // 1) adres 0'da ilk 8 bayt device descriptor (bMaxPacketSize0 icin)
    uint8_t s[8] = {0x80, 6, 0x00, 0x01, 0, 0, 8, 0};
    int r = usb_ctl(0, lowspd, 8, s, 8, 1, enum_buf);
    if (r < 8) { udbg("f:dev8\n"); return -1; }
    int epmax = enum_buf[7];
    if (epmax != 8 && epmax != 16 && epmax != 32 && epmax != 64) epmax = 8;

    // 2) adres ata
    int addr = uh_alloc_addr(); if (addr < 0) return -1;
    if (usb_setup8(0, lowspd, epmax, 0x00, 5, (uint16_t)addr, 0, 0) < 0) { udbg("f:addr\n"); return -1; }
    uh_addr_port[addr] = (uint8_t)(root_port + 1);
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
    int proto = 0, ep = 0, maxp = 0, iface = 0;
    usb_parse_cfg(enum_buf, r, &proto, &ep, &maxp, &iface);
    udbg2("cls", proto); udbg2("ep", ep); udbg2("maxp", maxp);

    if (proto == 9) {
        if (depth >= 2) return -1;
        if (usb_setup8(addr, lowspd, epmax, 0x00, 9, (uint16_t)cfgval, 0, 0) < 0) { udbg("f:setcfg\n"); return -1; }
        udelay(20);
        usb_hub_setup(addr, lowspd, epmax, depth, root_port);
        return 0;
    }
    if ((proto != 1 && proto != 2) || !ep) { udbg("f:proto\n"); return -1; }

    // 6) konfigurasyonu sec, HID boot protokolu + idle
    if (usb_setup8(addr, lowspd, epmax, 0x00, 9, (uint16_t)cfgval, 0, 0) < 0) { udbg("f:setcfg\n"); return -1; }
    usb_setup8(addr, lowspd, epmax, 0x21, 0x0B, 0, (uint16_t)iface, 0);   // SET_PROTOCOL = boot
    usb_setup8(addr, lowspd, epmax, 0x21, 0x0A, 0, (uint16_t)iface, 0);   // SET_IDLE = 0

    // 7) kaydet ve ilk kesme TD'sini kur
    int i = uh_alloc_slot();
    if (i < 0) return -1;
    UhDev *d = &udev[i];
    memset(d, 0, sizeof *d);
    d->present = 1; d->kind = proto; d->addr = addr; d->ep = ep; d->maxp = maxp; d->lowspd = lowspd; d->root_port = root_port;
    if (proto == 1) usb_kbd++; else usb_mouse++;
    mbar();
    qh_int[i].element = L_TERM;
    mbar();
    uh_arm_int(i, 0);
    return 0;
}

static int usb_enum_port(int port) {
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
    return usb_enum_dev((ps & 0x0100u) ? 1 : 0, 0, port);
}

static void uh_remove_root(int root_port) {
    for (int i = 0; i < MAX_USB; i++) {
        if (!udev[i].present || udev[i].root_port != root_port) continue;
        mbar();
        qh_int[i].element = L_TERM;
        mbar();
        if (udev[i].kind == 1) usb_kbd--; else usb_mouse--;
        memset(&udev[i], 0, sizeof udev[i]);
    }
    for (int a = 1; a <= 127; a++) if (uh_addr_port[a] == (uint8_t)(root_port + 1)) uh_addr_port[a] = 0;
}

static void uh_scan(void) {
    for (int p = 0; p < 2; p++) {
        uint16_t reg = (uint16_t)(uio + U_PORT1 + p * 2);
        uint16_t ps = i16(reg);
        if (!(ps & 0x0001u)) {
            if (uh_owner[p]) { uh_remove_root(p); uh_owner[p] = 0; }
            uh_fail[p] = 0;
            if (ps & 0x000Au) o16(reg, (uint16_t)((ps & 0x0104u) | 0x000Au));
        } else if (!uh_owner[p]) {
            if (!uh_fail[p]) {
                if (usb_enum_port(p) == 0) uh_owner[p] = 1;
                else uh_fail[p] = 1;
            }
            ps = i16(reg);
            if (ps & 0x000Au) o16(reg, (uint16_t)((ps & 0x0104u) | 0x000Au));
        } else if (ps & 0x000Au) {
            o16(reg, (uint16_t)((ps & 0x0104u) | 0x000Au));
        }
    }
}

static void uh_poll(void) {
    for (int i = 0; i < MAX_USB; i++) {
        UhDev *d = &udev[i];
        if (!d->present) continue;
        Td *t = &int_td[i];
        uint32_t st = t->status;
        if (st & TD_ACTIVE) {
            // QH element isaretcisi bizim arm etmemizi ezdi mi? (denetleyici cerceve sonu geri yazimi)
            if (qh_int[i].element != (uint32_t)(uintptr_t)t) {
                mbar();
                qh_int[i].element = (uint32_t)(uintptr_t)t;
                mbar();
            }
            continue;
        }
        mbar();
        int n = td_actlen(st), err = (st & TD_ERRBITS) != 0;
        qh_int[i].element = L_TERM;
        if (!err && n > 0 && n <= d->maxp && n <= (int)sizeof int_buf[i]) {
            if (d->kind == 1) hid_kbd(&d->hid, int_buf[i], n);
            else hid_mouse(int_buf[i], n);
        }
        int tg = d->toggle;
        if (!err) tg ^= 1;
        uh_arm_int(i, tg);
    }
    uint64_t now = plat_ms();
    if (now >= uh_next_scan) { uh_next_scan = now + 200; uh_scan(); }
}

static int uh_init(void) {
    int b = 0, d = 0, f = 0;
    if (!pci_class_find(0x0C0300u, &b, &d, &f)) return 0;
    uint32_t bar = pci_read32(b, d, f, 0x20);                 // BAR4
    udbg2("bar", (int)bar);
    if (!(bar & 1u)) return 0;
    uio = (uint16_t)(bar & ~3u);
    if (uio == 0 || uio == 0xFFF0) return 0;
    pci_write32(b, d, f, 4, pci_read32(b, d, f, 4) | 0x0005u);   // I/O + bus master

    o16(uio + U_CMD, 0x0000);
    udelay(2);
    o16(uio + U_CMD, 0x0002);                                   // HCRESET
    for (int i = 0; i < 100 && (i16(uio + U_CMD) & 0x0002); i++) udelay(1);
    udelay(2);

    qh_ctl.element = L_TERM;
    for (int i = 0; i < MAX_USB; i++) { qh_int[i].element = L_TERM; qh_int[i].link = (i + 1 < MAX_USB) ? L_QH(&qh_int[i + 1]) : L_TERM; }
    qh_ctl.link = L_QH(&qh_int[0]);
    for (int i = 0; i < 1024; i++) usb_fl[i] = L_QH(&qh_ctl);
    mbar();
    o32(uio + U_FLBASE, (uint32_t)(uintptr_t)usb_fl);
    o16(uio + U_STS, 0x003F);                                   // durum bitlerini temizle
    o16(uio + U_INTR, 0x0000);
    o16(uio + U_CMD, 0x00C1);                                   // RS | CF | MAXP64
    udelay(10);
    uh_ok = 1;
    uh_next_scan = plat_ms() + 200;
    uh_scan();
    udbg2("kbd", usb_kbd); udbg2("mouse", usb_mouse); udbg("done\n");
    return 1;
}

// =====================================================================
// xHCI (USB 3.x denetleyicisi - modern BIOS PC'leri ve QEMU qemu-xhci)
// =====================================================================
#define XH_MAX_SLOT 8
#define XH_MAX_DEV  4
#define XH_MAX_PORT 15
#define XH_CMD_RING 64
#define XH_EV_RING  256
#define XH_EP0_RING 64
#define XH_INT_RING 16

#define XT_NORMAL 1u
#define XT_SETUP  2u
#define XT_DATA   3u
#define XT_STATUS 4u
#define XT_LINK   6u
#define XC_ENABLE_SLOT 9u
#define XC_DISABLE_SLOT 10u
#define XC_ADDRESS 11u
#define XC_CONFIG_EP 12u
#define XC_EVALUATE 13u
#define XE_TRANSFER 32u
#define XE_CMD 33u
#define XE_PORT 34u

#define XPS_CCS (1u << 0)
#define XPS_PED (1u << 1)
#define XPS_PR  (1u << 4)
#define XPS_PP  (1u << 9)
#define XPS_CHG ((1u << 17) | (1u << 18) | (1u << 19) | (1u << 20) | (1u << 21) | (1u << 22) | (1u << 23))

typedef struct __attribute__((packed, aligned(16))) { uint64_t param; uint32_t status, control; } XTrb;
typedef struct __attribute__((packed)) { uint64_t base; uint32_t size, rsv; } XErst;
typedef struct { int enq; uint32_t cycle; } XRing;

static XTrb xh_cmd[XH_CMD_RING] __attribute__((aligned(64)));
static XTrb xh_ev[XH_EV_RING] __attribute__((aligned(64)));
static XErst xh_erst __attribute__((aligned(64)));
static uint64_t xh_dcbaa[XH_MAX_SLOT] __attribute__((aligned(64)));
static uint8_t xh_ictx[2048] __attribute__((aligned(64)));
static uint8_t xh_octx[XH_MAX_SLOT][256] __attribute__((aligned(64)));
static XTrb xh_ep0[XH_MAX_SLOT][XH_EP0_RING] __attribute__((aligned(64)));
static XTrb xh_intr[XH_MAX_DEV][XH_INT_RING] __attribute__((aligned(64)));
static uint8_t xh_intbuf[XH_MAX_DEV][16] __attribute__((aligned(64)));
static uint8_t xh_setup[8] __attribute__((aligned(16)));
static uint8_t xh_data[128] __attribute__((aligned(16)));

static volatile uint8_t *xh_mm;
static int xh_op, xh_rt, xh_db, xh_nports, xh_maxslots;
static int xh_evi, xh_evc;
static XRing xh_cring, xh_ep0r[XH_MAX_SLOT], xh_intr_ring[XH_MAX_DEV];

// komut tamamlama (xh_cmd icinde beklenir)
static int xh_cmd_got, xh_cmd_cc, xh_cmd_slot;
static uint64_t xh_cmd_ptr;
// EP0 transfer tamamlama (xh_ctl icinde beklenir)
static int xh_xfer_got, xh_xfer_cc, xh_xfer_len;
static uint64_t xh_xfer_ptr;

typedef struct {
    int present, kind;               // kind: 1 = klavye, 2 = fare
    int slot, port, speed, ep, maxp, dci;
    HidState hid;
} XDev;
static XDev xdev[XH_MAX_DEV];
static int xh_port_owner[XH_MAX_PORT + 1];   // 0 = bos, >0 = xdev+1, -1 = desteklenmeyen
static int xh_need_scan;
static uint64_t xh_next_scan;

static uint32_t xh_r32(int off) { uint32_t v = *(volatile uint32_t *)(xh_mm + off); asm volatile("" ::: "memory"); return v; }
static void xh_w32(int off, uint32_t v) { *(volatile uint32_t *)(xh_mm + off) = v; asm volatile("" ::: "memory"); }
static uint64_t xh_r64(int off) { uint64_t lo = xh_r32(off), hi = xh_r32(off + 4); return lo | (hi << 32); }
static void xh_w64(int off, uint64_t v) { xh_w32(off, (uint32_t)v); xh_w32(off + 4, (uint32_t)(v >> 32)); }

static void xh_ring_reset(XTrb *ring, int n, XRing *r) { memset(ring, 0, (size_t)n * sizeof(XTrb)); r->enq = 0; r->cycle = 1; mbar(); }

// Halkaya TRB yaz; son yuva Link TRB icin ayrilmistir. TRB'nin fiziksel adresini dondurur.
static uint64_t xh_ring_put(XTrb *ring, int n, XRing *r, uint64_t param, uint32_t status, uint32_t control) {
    if (r->enq >= n - 1) {
        XTrb *lk = &ring[n - 1];
        lk->param = (uint64_t)(uintptr_t)ring;
        lk->status = 0;
        lk->control = (XT_LINK << 10) | (1u << 1) | (r->cycle & 1u);   // TC = 1
        r->enq = 0;
        r->cycle ^= 1u;
        mbar();
    }
    XTrb *t = &ring[r->enq];
    uint64_t pa = (uint64_t)(uintptr_t)t;
    t->param = param;
    t->status = status;
    t->control = control | (r->cycle & 1u);
    r->enq++;
    mbar();
    return pa;
}

static void xh_clear_port_changes(int off, uint32_t ps) {
    uint32_t chg = ps & XPS_CHG;
    if (chg) xh_w32(off, (ps & XPS_PP) | chg);
}

static void xh_int_arm(int i) {
    XDev *d = &xdev[i];
    if (!d->present) return;
    uint32_t ctl = (XT_NORMAL << 10) | (1u << 5) | (1u << 2);   // IOC + ISP
    xh_ring_put(xh_intr[i], XH_INT_RING, &xh_intr_ring[i], (uint64_t)(uintptr_t)xh_intbuf[i], (uint32_t)d->maxp, ctl);
    mbar();
    xh_w32(xh_db + 4 * d->slot, (uint32_t)d->dci);
}

// Olay halkasindan gelen transfer tamamlanmalari
static void xh_handle_transfer(int slot, int epid, int len, int cc, uint64_t ptr) {
    if (epid == 1) {   // EP0 (kontrol) tamamlanmasi
        xh_xfer_got = 1; xh_xfer_cc = cc; xh_xfer_len = len; xh_xfer_ptr = ptr;
        return;
    }
    for (int i = 0; i < XH_MAX_DEV; i++) {
        XDev *d = &xdev[i];
        if (!d->present || d->slot != slot || d->dci != epid) continue;
        if ((cc == 1 || cc == 13) && len > 0 && len <= d->maxp && len <= (int)sizeof xh_intbuf[i]) {
            if (d->kind == 1) hid_kbd(&d->hid, xh_intbuf[i], len);
            else hid_mouse(xh_intbuf[i], len);
        }
        xh_int_arm(i);
        return;
    }
}

static void xh_process_events(void) {
    for (int guard = 0; guard < XH_EV_RING; guard++) {
        volatile XTrb *e = &xh_ev[xh_evi];
        uint32_t ctl = e->control;
        if ((ctl & 1u) != (uint32_t)xh_evc) break;
        uint64_t param = e->param;
        uint32_t st = e->status;
        mbar();
        int type = (int)((ctl >> 10) & 0x3Fu);
        int slot = (int)((ctl >> 24) & 0xFFu);
        int epid = (int)((ctl >> 16) & 0x1Fu);
        int cc = (int)((st >> 24) & 0xFFu);
        int len = (int)(st & 0xFFFFFFu);
        xh_evi++;
        if (xh_evi >= XH_EV_RING) { xh_evi = 0; xh_evc ^= 1; }
        // ERDP'yi tuketilen olayin otesine tasi ve EHB'yi temizle
        xh_w32(xh_rt + 0x20 + 0x18, (uint32_t)(uintptr_t)&xh_ev[xh_evi] | 8u);
        xh_w32(xh_rt + 0x20 + 0x1c, 0);
        if (type == XE_CMD) { xh_cmd_got = 1; xh_cmd_ptr = param; xh_cmd_cc = cc; xh_cmd_slot = slot; }
        else if (type == XE_TRANSFER) xh_handle_transfer(slot, epid, len, cc, param);
        else if (type == XE_PORT) xh_need_scan = 1;
    }
}

// xHCI komutu gonder ve tamamlanmasini bekle
static int xh_do_cmd(uint32_t type, int slot, uint64_t param, int *out_slot) {
    uint64_t pa = xh_ring_put(xh_cmd, XH_CMD_RING, &xh_cring, param, 0, (type << 10) | ((uint32_t)slot << 24));
    xh_cmd_got = 0; xh_cmd_cc = 0;
    mbar();
    xh_w32(xh_db, 0);
    uint64_t t0 = plat_ms();
    while (!(xh_cmd_got && xh_cmd_ptr == pa) && plat_ms() - t0 < 500) {
        xh_process_events();
        if (!(xh_cmd_got && xh_cmd_ptr == pa)) asm volatile("pause");
    }
    if (!(xh_cmd_got && xh_cmd_ptr == pa)) return -1;
    int ok = (xh_cmd_cc == 1);
    if (out_slot) *out_slot = xh_cmd_slot;
    xh_cmd_got = 0;
    return ok ? 0 : -2;
}
static void xh_disable_slot(int slot) {
    if (slot >= 1 && slot <= XH_MAX_SLOT) {
        xh_do_cmd(XC_DISABLE_SLOT, slot, 0, 0);
        xh_dcbaa[slot - 1] = 0;
        mbar();
    }
}

// Kontrol aktarimi (SETUP + DATA + STATUS TRB zinciri)
static int xh_ctl(int slot, int epmax, const uint8_t *setup, int len, int in, uint8_t *out) {
    if (len > (int)sizeof xh_data) len = (int)sizeof xh_data;
    if (epmax < 8) epmax = 8; if (epmax > 64) epmax = 64;
    for (int i = 0; i < 8; i++) xh_setup[i] = setup[i];
    if (len > 0 && !in && out) for (int i = 0; i < len; i++) xh_data[i] = out[i];
    XRing *r = &xh_ep0r[slot - 1];
    uint64_t sup = 0;
    for (int i = 0; i < 8; i++) sup |= (uint64_t)xh_setup[i] << (8 * i);
    int has_data = len > 0;
    uint32_t trt = has_data ? (in ? 3u : 2u) : 0u;
    uint32_t ctl = (XT_SETUP << 10) | (1u << 6) | (trt << 16) | (1u << 4);   // IDT + CH
    xh_ring_put(xh_ep0[slot - 1], XH_EP0_RING, r, sup, 8, ctl);
    int off = 0;
    while (off < len) {
        int c = len - off; if (c > epmax) c = epmax;
        uint32_t dctl = (XT_DATA << 10) | (in ? (1u << 16) : 0u) | (1u << 4);   // DIR + CH
        xh_ring_put(xh_ep0[slot - 1], XH_EP0_RING, r, (uint64_t)(uintptr_t)(xh_data + off), (uint32_t)c, dctl);
        off += c;
    }
    uint32_t dir_in = (has_data && in) ? 0u : 1u;   // veri girisi varsa status OUT, aksi halde IN
    uint32_t sctl = (XT_STATUS << 10) | (dir_in ? (1u << 16) : 0u) | (1u << 5);   // IOC, CH = 0
    uint64_t stpa = xh_ring_put(xh_ep0[slot - 1], XH_EP0_RING, r, 0, 0, sctl);
    xh_xfer_got = 0; xh_xfer_cc = 0; xh_xfer_len = 0; xh_xfer_ptr = 0;
    mbar();
    xh_w32(xh_db + 4 * slot, 1);
    uint64_t t0 = plat_ms();
    while (!(xh_xfer_got && xh_xfer_ptr == stpa) && plat_ms() - t0 < 500) {
        xh_process_events();
        if (!(xh_xfer_got && xh_xfer_ptr == stpa)) asm volatile("pause");
    }
    if (!(xh_xfer_got && xh_xfer_ptr == stpa)) { udbg("xh:ctl_to\n"); return -1; }
    int cc = xh_xfer_cc, got = xh_xfer_len;
    xh_xfer_got = 0;
    if (cc != 1 && !(cc == 13 && in)) { udbg2("xh:ctl_cc", cc); return -2; }
    if (in) {
        int cp = got; if (cp > len) cp = len; if (cp > (int)sizeof xh_data) cp = (int)sizeof xh_data;
        if (out) for (int i = 0; i < cp; i++) out[i] = xh_data[i];
        return cp;
    }
    return 0;
}
static int xh_ctl_req(int slot, int epmax, uint8_t rt, uint8_t req, uint16_t val, uint16_t idx, uint16_t len, uint8_t *buf) {
    uint8_t s[8] = {rt, req, (uint8_t)val, (uint8_t)(val >> 8), (uint8_t)idx, (uint8_t)(idx >> 8), (uint8_t)len, (uint8_t)(len >> 8)};
    return xh_ctl(slot, epmax, s, len, (rt & 0x80) ? 1 : 0, buf);
}

// Input context: slot + EP0 (Address Device / Evaluate Context) veya slot + EPx (Configure Endpoint)
static void xh_ictx_slot(int speed, int port, int ctx_entries) {
    uint32_t *sc = (uint32_t *)(xh_ictx + 32);
    sc[0] = ((uint32_t)speed << 20) | ((uint32_t)ctx_entries << 27);
    sc[1] = ((uint32_t)port << 16);
    sc[2] = 0; sc[3] = 0;
}
static void xh_ictx_ep(int slot, int dci, uint32_t dw0, uint32_t dw1, const void *ring, uint32_t dw4) {
    uint32_t *ec = (uint32_t *)(xh_ictx + 32 + 32 * dci);
    ec[0] = dw0;
    ec[1] = dw1;
    uint64_t pa = (uint64_t)(uintptr_t)ring;
    ec[2] = (uint32_t)pa | 1u;   // DCS = 1
    ec[3] = (uint32_t)(pa >> 32);
    ec[4] = dw4;
    (void)slot;
}

// Bir xHCI kok portundaki cihazi numaralandir. Basariliysa xdev indeksi+1 dondurur.
static int xh_enum_port(int port, int speed) {
    int di = -1;
    for (int i = 0; i < XH_MAX_DEV; i++) if (!xdev[i].present) { di = i; break; }
    if (di < 0) return 0;
    int slot = 0;
    if (xh_do_cmd(XC_ENABLE_SLOT, 0, 0, &slot) != 0 || slot < 1 || slot > XH_MAX_SLOT) {
        if (slot >= 1 && slot <= XH_MAX_SLOT) xh_disable_slot(slot);
        return 0;
    }
    memset(xh_octx[slot - 1], 0, sizeof xh_octx[slot - 1]);
    xh_dcbaa[slot - 1] = (uint64_t)(uintptr_t)xh_octx[slot - 1];
    xh_ring_reset(xh_ep0[slot - 1], XH_EP0_RING, &xh_ep0r[slot - 1]);
    mbar();

    int ep0max = (speed == 3) ? 64 : 8;
    memset(xh_ictx, 0, sizeof xh_ictx);
    uint32_t *ic = (uint32_t *)xh_ictx;
    ic[0] = 0; ic[1] = 0x3;       // slot + EP0 ekle
    xh_ictx_slot(speed, port, 1);
    xh_ictx_ep(slot, 1, 0, ((uint32_t)ep0max << 16) | (4u << 3) | (3u << 1), xh_ep0[slot - 1], 8);
    mbar();
    if (xh_do_cmd(XC_ADDRESS, slot, (uint64_t)(uintptr_t)xh_ictx, 0) != 0) { udbg("xh:f:addr\n"); xh_disable_slot(slot); return 0; }

    // 1) ilk 8 bayt device descriptor
    int r = xh_ctl_req(slot, ep0max, 0x80, 6, 0x0100, 0, 8, enum_buf);
    if (r < 8) { udbg("xh:f:dev8\n"); xh_disable_slot(slot); return 0; }
    int actual = enum_buf[7];
    if (actual != 8 && actual != 16 && actual != 32 && actual != 64) actual = 8;
    if (actual != ep0max) {
        // Evaluate Context ile EP0 max packet'i gercek degerine guncelle
        memset(xh_ictx, 0, sizeof xh_ictx);
        ic = (uint32_t *)xh_ictx; ic[0] = 0; ic[1] = 0x3;
        xh_ictx_slot(speed, port, 1);
        xh_ictx_ep(slot, 1, 0, ((uint32_t)actual << 16) | (4u << 3) | (3u << 1), xh_ep0[slot - 1], 8);
        mbar();
        if (xh_do_cmd(XC_EVALUATE, slot, (uint64_t)(uintptr_t)xh_ictx, 0) != 0) { udbg("xh:f:eval\n"); xh_disable_slot(slot); return 0; }
        ep0max = actual;
    }

    // 2) tam device descriptor
    r = xh_ctl_req(slot, ep0max, 0x80, 6, 0x0100, 0, 18, enum_buf);
    if (r < 18) { udbg("xh:f:dev\n"); xh_disable_slot(slot); return 0; }

    // 3) konfigurasyon descriptor'u (once 9 bayt, sonra tamami)
    r = xh_ctl_req(slot, ep0max, 0x80, 6, 0x0200, 0, 9, enum_buf);
    if (r < 9) { udbg("xh:f:cfg9\n"); xh_disable_slot(slot); return 0; }
    int tot = enum_buf[2] | (enum_buf[3] << 8);
    if (tot < 9) { xh_disable_slot(slot); return 0; }
    if (tot > 128) tot = 128;
    r = xh_ctl_req(slot, ep0max, 0x80, 6, 0x0200, 0, (uint16_t)tot, enum_buf);
    if (r < 9) { udbg("xh:f:cfg\n"); xh_disable_slot(slot); return 0; }
    int cfgval = enum_buf[5];

    // 4) arayuz: HID boot klavye/fare (xHCI'de hub zinciri henuz desteklenmiyor)
    int proto = 0, ep = 0, maxp = 0, iface = 0;
    usb_parse_cfg(enum_buf, r, &proto, &ep, &maxp, &iface);
    udbg2("xh:cls", proto); udbg2("xh:ep", ep); udbg2("xh:maxp", maxp);
    if ((proto != 1 && proto != 2) || !ep || !maxp) { udbg("xh:f:proto\n"); xh_disable_slot(slot); return 0; }

    // 5) konfigurasyonu sec
    if (xh_ctl_req(slot, ep0max, 0x00, 9, (uint16_t)cfgval, 0, 0, 0) < 0) { udbg("xh:f:setcfg\n"); xh_disable_slot(slot); return 0; }

    // 6) kesme IN ucunu yapilandir (DCI = 2*ep + 1)
    int dci = ep * 2 + 1;
    if (dci < 2 || dci > 31) { xh_disable_slot(slot); return 0; }
    xh_ring_reset(xh_intr[di], XH_INT_RING, &xh_intr_ring[di]);
    memset(xh_ictx, 0, sizeof xh_ictx);
    ic = (uint32_t *)xh_ictx; ic[0] = 0; ic[1] = 1u | (1u << dci);
    xh_ictx_slot(speed, port, dci);
    xh_ictx_ep(slot, dci, 4u << 16, ((uint32_t)maxp << 16) | (7u << 3) | (3u << 1), xh_intr[di], (uint32_t)maxp);
    mbar();
    if (xh_do_cmd(XC_CONFIG_EP, slot, (uint64_t)(uintptr_t)xh_ictx, 0) != 0) { udbg("xh:f:cfgep\n"); xh_disable_slot(slot); return 0; }

    // 7) HID boot protokolu + idle
    if (xh_ctl_req(slot, ep0max, 0x21, 0x0B, 0, (uint16_t)iface, 0, 0) < 0) { udbg("xh:f:proto\n"); xh_disable_slot(slot); return 0; }
    xh_ctl_req(slot, ep0max, 0x21, 0x0A, 0, (uint16_t)iface, 0, 0);

    // 8) kaydet ve ilk kesme TRB'sini kur
    XDev *d = &xdev[di];
    memset(d, 0, sizeof *d);
    d->present = 1; d->kind = proto; d->slot = slot; d->port = port; d->speed = speed;
    d->ep = ep; d->maxp = maxp; d->dci = dci;
    if (proto == 1) usb_kbd++; else usb_mouse++;
    mbar();
    xh_int_arm(di);
    return di + 1;
}

static void xh_remove_dev(int di) {
    XDev *d = &xdev[di];
    if (!d->present) return;
    int slot = d->slot;
    xh_disable_slot(slot);
    if (d->kind == 1) usb_kbd--; else if (d->kind == 2) usb_mouse--;
    for (int p = 1; p <= XH_MAX_PORT; p++) if (xh_port_owner[p] == di + 1) xh_port_owner[p] = 0;
    memset(d, 0, sizeof *d);
}

static void xh_scan_ports(void) {
    for (int p = 1; p <= xh_nports && p <= XH_MAX_PORT; p++) {
        int off = xh_op + 0x400 + (p - 1) * 0x10;
        uint32_t ps = xh_r32(off);
        if (!(ps & XPS_CCS)) {
            if (xh_port_owner[p] > 0) {
                int di = xh_port_owner[p] - 1;
                xh_remove_dev(di);
            }
            xh_port_owner[p] = 0;
            if (ps & XPS_CHG) xh_clear_port_changes(off, ps);
            continue;
        }
        if (xh_port_owner[p] != 0) {
            if (xh_port_owner[p] > 0 && (ps & XPS_CHG)) xh_clear_port_changes(off, ps);
            continue;
        }
        // yeni cihaz: once degisim bitlerini temizle, gerekirse portu resetle
        if (ps & XPS_CHG) { xh_clear_port_changes(off, ps); ps = xh_r32(off); }
        if (!(ps & XPS_PED)) {
            xh_w32(off, (ps & XPS_PP) | XPS_PR);       // port reset
            uint64_t t0 = plat_ms();
            do { ps = xh_r32(off); if (!(ps & XPS_PR)) break; udelay(1); } while (plat_ms() - t0 < 200);
            udelay(10);
            ps = xh_r32(off);
            xh_clear_port_changes(off, ps);
            ps = xh_r32(off);
        }
        int speed = (int)((ps >> 10) & 0x0F);
        if (!(ps & XPS_CCS) || !(ps & XPS_PED) || speed < 1 || speed > 3) {
            // SuperSpeed (4) veya basarisiz: bu portu atla; cihaz cikarilinca yeniden denenir
            udbg2("xh:skip_spd", speed);
            xh_port_owner[p] = -1;
            continue;
        }
        int r = xh_enum_port(p, speed);
        xh_port_owner[p] = r > 0 ? r : -1;
        if (r) xh_need_scan = 0;
    }
}

static void xh_poll(void) {
    xh_process_events();
    uint64_t now = plat_ms();
    if (xh_need_scan || now >= xh_next_scan) {
        xh_need_scan = 0;
        xh_next_scan = now + 200;
        xh_scan_ports();
        xh_process_events();
    }
}

static int xh_init(void) {
    int b = 0, d = 0, f = 0;
    if (!pci_class_find(0x0C0330u, &b, &d, &f)) return 0;
    uint32_t cmd = pci_read32(b, d, f, 4);
    pci_write32(b, d, f, 4, (cmd | 0x6u | 0x400u));   // bellek + bus master + INTx kapali
    uint32_t lo = pci_read32(b, d, f, 0x10);
    uint64_t base = lo & ~0xFu;
    if (((lo >> 1) & 3u) == 2u) {
        uint32_t hi = pci_read32(b, d, f, 0x14);
        base |= (uint64_t)hi << 32;
    } else if (((lo >> 1) & 3u) == 1u) {
        return 0;   // beklenmeyen G/Ç BAR'i
    }
    if (!base || base >= 0x100000000ull) { udbg("xh:bar\n"); return 0; }
    xh_mm = (volatile uint8_t *)(uintptr_t)base;

    uint32_t caplen = xh_mm[0];
    if (caplen < 0x20 || caplen > 0x100) return 0;
    xh_op = (int)caplen;
    uint32_t hcs1 = xh_r32(0x04);
    xh_maxslots = (int)(hcs1 & 0xFFu);
    xh_nports = (int)((hcs1 >> 24) & 0xFFu);
    uint32_t dboff = xh_r32(0x14) & ~3u;
    uint32_t rtsoff = xh_r32(0x18) & ~0x1Fu;
    if (xh_maxslots < 1 || xh_nports < 1 || dboff < 0x20u || rtsoff < 0x20u) return 0;
    if (xh_nports > XH_MAX_PORT) xh_nports = XH_MAX_PORT;
    xh_rt = (int)rtsoff; xh_db = (int)dboff;

    // 1) denetleyiciyi resetle (HCRST)
    xh_w32(xh_op + 0x00, 2u);
    uint64_t t0 = plat_ms();
    while ((xh_r32(xh_op + 0x00) & 2u) && plat_ms() - t0 < 250) asm volatile("pause");
    t0 = plat_ms();
    while ((xh_r32(xh_op + 0x04) & (1u << 11)) && plat_ms() - t0 < 250) asm volatile("pause");

    // 2) olay halkasi + ERST
    memset(xh_ev, 0, sizeof xh_ev);
    xh_evi = 0; xh_evc = 1;
    xh_erst.base = (uint64_t)(uintptr_t)xh_ev;
    xh_erst.size = XH_EV_RING;
    xh_erst.rsv = 0;
    mbar();
    xh_w32(xh_rt + 0x20 + 0x00, 0);            // IMAN: kesme kapali
    xh_w32(xh_rt + 0x20 + 0x04, 0);            // IMOD
    xh_w32(xh_rt + 0x20 + 0x08, 1);            // ERSTSZ = 1 segment
    xh_w32(xh_rt + 0x20 + 0x10, (uint32_t)(uintptr_t)&xh_erst);
    xh_w32(xh_rt + 0x20 + 0x14, (uint32_t)((uint64_t)(uintptr_t)&xh_erst >> 32));
    xh_w32(xh_rt + 0x20 + 0x18, (uint32_t)(uintptr_t)xh_ev | 8u);   // ERDP + EHB
    xh_w32(xh_rt + 0x20 + 0x1c, 0);

    // 3) komut halkasi
    xh_ring_reset(xh_cmd, XH_CMD_RING, &xh_cring);
    mbar();
    xh_w32(xh_op + 0x18, (uint32_t)(uintptr_t)xh_cmd | 1u);   // CRCR low + RCS
    xh_w32(xh_op + 0x1c, (uint32_t)((uint64_t)(uintptr_t)xh_cmd >> 32));
    // 4) DCBAA + CONFIG
    memset(xh_dcbaa, 0, sizeof xh_dcbaa);
    mbar();
    xh_w64(xh_op + 0x30, (uint64_t)(uintptr_t)xh_dcbaa);
    int slots = xh_maxslots > XH_MAX_SLOT ? XH_MAX_SLOT : xh_maxslots;
    xh_w32(xh_op + 0x38, (uint32_t)slots);
    // 5) calistir
    xh_w32(xh_op + 0x00, 1u);                  // USBCMD.RS
    t0 = plat_ms();
    while ((xh_r32(xh_op + 0x04) & 1u) && plat_ms() - t0 < 250) asm volatile("pause");
    udelay(5);
    xh_ok = 1;
    xh_next_scan = plat_ms() + 200;
    xh_scan_ports();
    xh_process_events();
    udbg2("xh:kbd", usb_kbd); udbg2("xh:mouse", usb_mouse);
    return 1;
}

// =====================================================================
void usb_init(void) {
    uh_ok = 0; xh_ok = 0;
    usb_kbd = 0; usb_mouse = 0;
    memset(udev, 0, sizeof udev);
    memset(xdev, 0, sizeof xdev);
    memset(uh_owner, 0, sizeof uh_owner);
    memset(uh_fail, 0, sizeof uh_fail);
    memset(uh_addr_port, 0, sizeof uh_addr_port);
    memset(xh_port_owner, 0, sizeof xh_port_owner);
    uh_init();
    xh_init();
    udbg2("usb_kbd", usb_kbd); udbg2("usb_mouse", usb_mouse);
}

void usb_poll(void) {
    if (uh_ok) uh_poll();
    if (xh_ok) xh_poll();
}
