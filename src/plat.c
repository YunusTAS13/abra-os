#include "kdefs.h"

int g_platform, g_layout = 0, g_mouse_speed = 1, g_tz_hours = 0;
static BootInfo BI;
static uint64_t tsc0, tsc_per_ms = 2000000;
static HostOps *H;

static inline void outb(uint16_t p, uint8_t v) { asm volatile("outb %0,%1" ::"a"(v), "Nd"(p)); }
static inline void outw(uint16_t p, uint16_t v) { asm volatile("outw %0,%1" ::"a"(v), "Nd"(p)); }
static inline uint8_t inb(uint16_t p) { uint8_t v; asm volatile("inb %1,%0" : "=a"(v) : "Nd"(p)); return v; }
static inline uint16_t inw(uint16_t p) { uint16_t v; asm volatile("inw %1,%0" : "=a"(v) : "Nd"(p)); return v; }
static inline uint64_t rdtsc(void) { uint32_t a, d; asm volatile("rdtsc" : "=a"(a), "=d"(d)); return ((uint64_t)d << 32) | a; }
static inline void cpuid(uint32_t l, uint32_t *a, uint32_t *b, uint32_t *c, uint32_t *d) {
    asm volatile("cpuid" : "=a"(*a), "=b"(*b), "=c"(*c), "=d"(*d) : "a"(l), "c"(0));
}
const char *plat_name(void) { return g_platform == 0 ? "BIOS (Legacy)" : g_platform == 1 ? "UEFI x64" : "Test (host)"; }
void cpu_brand(char *out) {
    uint32_t r[4]; cpuid(0x80000000, &r[0], &r[1], &r[2], &r[3]);
    if (r[0] < 0x80000004) { strncpy_s(out, "x86-64", 48); return; }
    for (int i = 0; i < 3; i++) { cpuid(0x80000002 + i, &r[0], &r[1], &r[2], &r[3]); memcpy(out + i * 16, r, 16); }
    out[48] = 0; char *p = out; while (*p == ' ') p++; if (p != out) memmove(out, p, strlen(p) + 1);
}

uint64_t plat_ms(void) {
    if (g_platform == 2 && H) return H->ms();
    return (rdtsc() - tsc0) / tsc_per_ms;
}
void plat_idle(void) { for (int i = 0; i < 200; i++) asm volatile("pause"); }

// ================= KLAVYE TABLOLARI (BIOS) =================
static const char us_n[] = "\0\033" "1234567890-=\b\t" "qwertyuiop[]\n\0" "asdfghjkl;'`\0\\" "zxcvbnm,./\0*\0 ";
static const char us_s[] = "\0\033" "!@#$%^&*()_+\b\t" "QWERTYUIOP{}\n\0" "ASDFGHJKL:\"~\0|" "ZXCVBNM<>?\0*\0 ";
static const struct { uint8_t sc; uint16_t n, s, a; } tr_ovr[] = {
    {0x29, '"', 0xE9, '<'}, {0x03, '2', '\'', 0}, {0x04, '3', '^', '#'}, {0x05, '4', '+', '$'}, {0x06, '5', '%', 0},
    {0x07, '6', '&', 0}, {0x08, '7', '/', '{'}, {0x09, '8', '(', '['}, {0x0A, '9', ')', ']'}, {0x0B, '0', '=', '}'},
    {0x0C, '*', '?', '\\'}, {0x0D, '-', '_', '|'}, {0x10, 'q', 'Q', '@'}, {0x17, 0x131, 'I', 0},
    {0x1A, 0x11F, 0x11E, 0}, {0x1B, 0xFC, 0xDC, '~'}, {0x27, 0x15F, 0x15E, 0}, {0x28, 'i', 0x130, 0},
    {0x2B, ',', ';', '`'}, {0x33, 0xF6, 0xD6, 0}, {0x34, 0xE7, 0xC7, 0}, {0x35, '.', ':', 0}, {0x56, '<', '>', '|'},
};
static int is_letter_sc(int sc) {
    return (sc >= 0x10 && sc <= 0x19) || (sc >= 0x1E && sc <= 0x26) || (sc >= 0x2C && sc <= 0x32) ||
           (g_layout == 0 && (sc == 0x1A || sc == 0x1B || sc == 0x27 || sc == 0x28 || sc == 0x33 || sc == 0x34));
}
static uint32_t translate_sc(int sc, int shift, int altgr, int caps) {
    uint32_t c = 0;
    if (sc > 0x39 && sc != 0x56) return 0;
    if (sc < 0x3A) c = shift ? us_s[sc] : us_n[sc];
    if (g_layout == 0) {
        for (unsigned i = 0; i < sizeof tr_ovr / sizeof tr_ovr[0]; i++) if (tr_ovr[i].sc == sc) {
            if (altgr && tr_ovr[i].a) return tr_ovr[i].a;
            c = shift ? tr_ovr[i].s : tr_ovr[i].n;
            if (caps && is_letter_sc(sc) && !shift) c = tr_upper(tr_ovr[i].n);
            else if (caps && is_letter_sc(sc) && shift) c = tr_lower(tr_ovr[i].s);
            return c;
        }
    }
    if (caps && is_letter_sc(sc)) {
        c = shift ? tr_lower(us_s[sc]) : tr_upper(us_n[sc]);
        if (g_layout == 1) c = shift ? (us_n[sc]) : us_s[sc];
    }
    return c;
}

// ================= PS/2 =================
static int ps2_ok, mouse_pkt4;
static int sh_l, sh_r, ct_l, ct_r, al_l, al_r, caps, numlk = 1, e0;
static uint8_t mpk[4]; static int mpn, mbtn;
static int ps2_wait_in(void) { for (int i = 0; i < 100000; i++) if (!(inb(0x64) & 2)) return 1; return 0; }
static int ps2_wait_out(void) { for (int i = 0; i < 100000; i++) if (inb(0x64) & 1) return 1; return 0; }
static int ps2_dev_cmd(int mouse, uint8_t v) {
    if (mouse) { if (!ps2_wait_in()) return 0; outb(0x64, 0xD4); }
    if (!ps2_wait_in()) return 0; outb(0x60, v);
    for (int t = 0; t < 4; t++) { if (!ps2_wait_out()) return 0; uint8_t r = inb(0x60); if (r == 0xFA) return 1; if (r == 0xFE) return 0; }
    return 0;
}
static void ps2_init(void) {
    for (int i = 0; i < 64 && (inb(0x64) & 1); i++) inb(0x60);
    ps2_wait_in(); outb(0x64, 0xA8);
    ps2_wait_in(); outb(0x64, 0x20); uint8_t cfg = ps2_wait_out() ? inb(0x60) : 0x45;
    cfg = (cfg | 0x43) & ~0x30; cfg &= ~0x03;          // ceviri acik, saatler acik, IRQ kapali (polling)
    ps2_wait_in(); outb(0x64, 0x60); ps2_wait_in(); outb(0x60, cfg);
    ps2_dev_cmd(0, 0xF0); ps2_wait_in(); outb(0x60, 2); ps2_wait_out(); inb(0x60);  // set 2 (ceviri ile set 1 gelir)
    ps2_dev_cmd(0, 0xF4);
    ps2_dev_cmd(1, 0xF6);
    // IntelliMouse tekerlek dizisi
    ps2_dev_cmd(1, 0xF3); ps2_dev_cmd(1, 200); ps2_dev_cmd(1, 0xF3); ps2_dev_cmd(1, 100); ps2_dev_cmd(1, 0xF3); ps2_dev_cmd(1, 80);
    if (ps2_dev_cmd(1, 0xF2) && ps2_wait_out()) { if (inb(0x60) == 3) mouse_pkt4 = 1; }
    ps2_dev_cmd(1, 0xF4);
    ps2_ok = 1;
}
static KeyEvent kq[32]; static int kq_h, kq_t;
static void kq_push(uint32_t key, uint32_t mods) {
    int n = (kq_t + 1) & 31; if (n == kq_h) return;
    kq[kq_t].key = key; kq[kq_t].mods = mods; kq_t = n;
}
static MouseEvt macc; static int mdirty;
// Fare dugmesi kenarlarini kaybetmemek icin kucuk kuyruk (hizli bas-birak dahil).
static uint8_t mbq[32]; static int mbq_h, mbq_t, mbtn_rep;
static void mbtn_hw_set(int b) {
    b &= 7;
    int last = (mbq_h == mbq_t) ? mbtn_rep : mbq[(mbq_t - 1) & 31];
    if (b == last) return;
    int n = (mbq_t + 1) & 31;
    if (n == mbq_h) mbq_h = (mbq_h + 1) & 31;
    mbq[mbq_t] = (uint8_t)b; mbq_t = n;
}
static void kbd_byte(uint8_t b) {
    if (b == 0xE0) { e0 = 1; return; }
    if (b == 0xFA || b == 0xAA || b == 0xFE || b == 0xE1) return;
    int rel = b & 0x80, sc = b & 0x7F, ex = e0; e0 = 0;
    if (sc == 0x2A && !ex) { sh_l = !rel; return; }
    if (sc == 0x36) { sh_r = !rel; return; }
    if (sc == 0x1D) { if (ex) ct_r = !rel; else ct_l = !rel; return; }
    if (sc == 0x38) { if (ex) al_r = !rel; else al_l = !rel; return; }
    if (rel) return;
    if (sc == 0x3A) { caps = !caps; return; }
    if (sc == 0x45) { numlk = !numlk; return; }
    int shift = sh_l || sh_r, ctrl = ct_l || ct_r, alt = al_l, altgr = al_r || (g_layout == 0 && ctrl && al_l);
    uint32_t mods = (shift ? MOD_SHIFT : 0) | (ctrl ? MOD_CTRL : 0) | (alt ? MOD_ALT : 0);
    uint32_t k = 0;
    if (ex || (sc >= 0x47 && sc <= 0x53 && !numlk)) {
        switch (sc) {
        case 0x48: k = K_UP; break; case 0x50: k = K_DOWN; break; case 0x4B: k = K_LEFT; break; case 0x4D: k = K_RIGHT; break;
        case 0x47: k = K_HOME; break; case 0x4F: k = K_END; break; case 0x49: k = K_PGUP; break; case 0x51: k = K_PGDN; break;
        case 0x53: k = K_DEL; break; case 0x52: k = K_INS; break; case 0x1C: k = K_ENTER; break; case 0x35: k = '/'; break;
        }
    } else if (sc >= 0x3B && sc <= 0x44) k = K_F1 + (sc - 0x3B);
    else if (sc == 0x57) k = K_F11; else if (sc == 0x58) k = K_F12;
    else if (sc >= 0x47 && sc <= 0x53 && numlk) {
        static const char kp[] = "789-456+1230."; k = kp[sc - 0x47];
    } else if (sc == 0x37) k = '*';
    else {
        k = translate_sc(sc, shift, altgr, caps);
        if (k == '\n') k = K_ENTER;
        if (ctrl && !altgr && k < 0x100 && k >= 'A') k = tr_lower(k) < 0x80 ? tr_lower(k) : k;
        if (ctrl && !altgr && k == 0x131) k = 'i';
    }
    if (k) kq_push(k, mods);
}
static void mouse_byte(uint8_t b) {
    if (mpn == 0 && !(b & 8)) return;
    mpk[mpn++] = b;
    if (mpn < (mouse_pkt4 ? 4 : 3)) return;
    mpn = 0;
    int dx = mpk[1] - ((mpk[0] & 0x10) ? 256 : 0), dy = mpk[2] - ((mpk[0] & 0x20) ? 256 : 0);
    if (mpk[0] & 0xC0) { dx = dy = 0; }
    macc.dx += dx; macc.dy -= dy; mbtn_hw_set(mpk[0] & 7);
    if (mouse_pkt4) { int w = mpk[3] & 15; if (w & 8) w -= 16; macc.wheel -= w; }
    mdirty = 1;
}
static void ps2_pump(void) {
    for (int i = 0; i < 64; i++) {
        uint8_t st = inb(0x64);
        if (!(st & 1)) break;
        uint8_t b = inb(0x60);
        if (st & 0x20) { if (!usb_mouse_present()) mouse_byte(b); }
        else { if (!usb_kbd_present()) kbd_byte(b); }
    }
}
// USB HID surucusu (usb.c) cagirir: ham PS/2 scancode baytlarini ve fare hareketini mevcut akisa besler.
void plat_usb_sc(uint8_t b) { kbd_byte(b); }
void plat_usb_mouse(int dx, int dy, int btn, int wheel) {
    macc.dx += dx; macc.dy += dy; mbtn_hw_set(btn); macc.wheel -= wheel; mdirty = 1;
}

// ================= UEFI =================
#define EFIAPI __attribute__((ms_abi))
typedef uint64_t UINTN, EFI_STATUS;
typedef struct { uint32_t a; uint16_t b, c; uint8_t d[8]; } GUID;
typedef struct { uint16_t sc, ch; } EFI_KEY;
typedef struct { EFI_KEY key; uint32_t shift; uint8_t toggle; } EFI_KEYDATA;
typedef struct TIN { EFI_STATUS (EFIAPI *Reset)(struct TIN *, uint8_t); EFI_STATUS (EFIAPI *Read)(struct TIN *, EFI_KEY *); void *Wait; } TIN;
typedef struct TINX { EFI_STATUS (EFIAPI *Reset)(struct TINX *, uint8_t); EFI_STATUS (EFIAPI *Read)(struct TINX *, EFI_KEYDATA *); } TINX;
typedef struct TOUT { void *Reset, *OutputString, *TestString, *QueryMode, *SetMode, *SetAttribute, *ClearScreen, *SetCursorPosition;
    EFI_STATUS (EFIAPI *EnableCursor)(struct TOUT *, uint8_t); void *Mode; } TOUT;
typedef struct { uint32_t Version, HRes, VRes, PixelFormat; uint32_t RM, GM, BM, XM; uint32_t PPS; } GOPINFO;
typedef struct { uint32_t Max, Mode; GOPINFO *Info; UINTN Size; uint64_t FbBase; UINTN FbSize; } GOPMODE;
typedef struct GOP {
    EFI_STATUS (EFIAPI *Query)(struct GOP *, uint32_t, UINTN *, GOPINFO **);
    EFI_STATUS (EFIAPI *SetMode)(struct GOP *, uint32_t);
    EFI_STATUS (EFIAPI *Blt)(struct GOP *, void *, uint32_t, UINTN, UINTN, UINTN, UINTN, UINTN, UINTN, UINTN);
    GOPMODE *Mode; } GOP;
typedef struct { int32_t X, Y, Z; uint8_t L, R; } SPSTATE;
typedef struct { uint64_t RX, RY, RZ; uint8_t L, R; } SPMODE;
typedef struct SP { EFI_STATUS (EFIAPI *Reset)(struct SP *, uint8_t); EFI_STATUS (EFIAPI *Get)(struct SP *, SPSTATE *); void *Wait; SPMODE *Mode; } SP;
typedef struct { uint64_t X, Y, Z; uint32_t Btn; } APSTATE;
typedef struct { uint64_t MinX, MinY, MinZ, MaxX, MaxY, MaxZ; uint32_t Attr; } APMODE;
typedef struct AP { EFI_STATUS (EFIAPI *Reset)(struct AP *, uint8_t); EFI_STATUS (EFIAPI *Get)(struct AP *, APSTATE *); void *Wait; APMODE *Mode; } AP;
typedef struct {
    uint64_t hdr[3]; void *f[2];
    EFI_STATUS (EFIAPI *AllocPages)(uint32_t, uint32_t, UINTN, uint64_t *);
    void *f2[3];
    void *f3[10];
    EFI_STATUS (EFIAPI *HandleProtocol)(void *, const GUID *, void **);
    void *f4[11];
    EFI_STATUS (EFIAPI *Stall)(UINTN);
    EFI_STATUS (EFIAPI *Watchdog)(UINTN, uint64_t, UINTN, void *);
    void *f6[6];
    EFI_STATUS (EFIAPI *LocateHandleBuffer)(uint32_t, const GUID *, void *, UINTN *, void ***);
    EFI_STATUS (EFIAPI *LocateProtocol)(const GUID *, void *, void **);
} EFI_BS;
typedef struct { uint64_t hdr[3]; void *f[10]; void (EFIAPI *Reset)(uint32_t, EFI_STATUS, UINTN, void *); } EFI_RT;
typedef struct { uint64_t hdr[3]; uint16_t *vendor; uint32_t rev; void *cih; TIN *ConIn; void *coh; TOUT *ConOut; void *seh; void *StdErr;
    EFI_RT *RT; EFI_BS *BS; } EFI_ST;
static EFI_ST *ST; static EFI_BS *BS; static TINX *tinx; static TIN *tin;
static GOP *gop; static SP *sps[8]; static int nsp; static AP *aps[4]; static int nap;
static const GUID G_GOP = {0x9042a9de, 0x23dc, 0x4a38, {0x96, 0xfb, 0x7a, 0xde, 0xd0, 0x80, 0x51, 0x6a}};
static const GUID G_SP = {0x31878c87, 0x0b75, 0x11d5, {0x9a, 0x4f, 0x00, 0x90, 0x27, 0x3f, 0xc1, 0x4d}};
static const GUID G_AP = {0x8d59d32b, 0xc655, 0x4ae9, {0x9b, 0x15, 0xf2, 0x59, 0x04, 0x99, 0x2a, 0x43}};
static const GUID G_TINX = {0xdd9e7534, 0x7762, 0x4698, {0x8c, 0x14, 0xf5, 0x85, 0x17, 0xa6, 0x25, 0xaa}};
void plat_gop_blt(void *buf, int x, int y, int w, int h, uint32_t pitch) {
    if (gop) gop->Blt(gop, buf, 2, x, y, x, y, w, h, pitch);
}
static int ex_btn;

static uint32_t us_to_tr(uint32_t c) {
    static const char from[] = ";:'\",<.>/?[{]}\\|-_=+`~@#$^&*()";
    static const uint16_t to[] = {0x15F, 0x15E, 'i', 0x130, 0xF6, 0xD6, 0xE7, 0xC7, '.', ':', 0x11F, 0x11E, 0xFC, 0xDC, ',', ';',
                                  '*', '?', '-', '_', '"', 0xE9, '\'', '^', '+', '&', '/', '(', ')', '='};
    if (c == 'i') return 0x131;
    if (c == 'I') return 'I';
    if (c < 128) for (int i = 0; from[i]; i++) if (from[i] == (char)c) return to[i];
    return c;
}
static int efi_poll_key(KeyEvent *k) {
    EFI_KEY key; uint32_t mods = 0;
    if (tinx) {
        EFI_KEYDATA kd;
        if (tinx->Read(tinx, &kd)) return 0;
        key = kd.key;
        if (kd.shift & 0x80000000u) {
            if (kd.shift & 3) mods |= MOD_SHIFT; if (kd.shift & 0xC) mods |= MOD_CTRL; if (kd.shift & 0x30) mods |= MOD_ALT;
        }
    } else if (tin) { if (tin->Read(tin, &key)) return 0; }
    else return 0;
    uint32_t c = 0;
    switch (key.sc) {
    case 1: c = K_UP; break; case 2: c = K_DOWN; break; case 3: c = K_RIGHT; break; case 4: c = K_LEFT; break;
    case 5: c = K_HOME; break; case 6: c = K_END; break; case 7: c = K_INS; break; case 8: c = K_DEL; break;
    case 9: c = K_PGUP; break; case 10: c = K_PGDN; break; case 0x17: c = K_ESC; break;
    default:
        if (key.sc >= 0x0B && key.sc <= 0x14) c = K_F1 + key.sc - 0x0B;
        else if (key.sc == 0x15) c = K_F11; else if (key.sc == 0x16) c = K_F12;
        else {
            c = key.ch;
            if (c == 13) c = K_ENTER;
            else if (c >= 1 && c <= 26 && c != 8 && c != 9 && c != 10) { c = 'a' + c - 1; mods |= MOD_CTRL; }
            else if (g_layout == 0 && !(mods & MOD_CTRL)) c = us_to_tr(c);
        }
    }
    if (!c) return 0;
    k->key = c; k->mods = mods; return 1;
}
static int efi_poll_mouse(MouseEvt *m) {
    int got = 0; memset(m, 0, sizeof *m);
    for (int i = 0; i < nsp; i++) {
        SPSTATE s;
        if (sps[i]->Get(sps[i], &s)) continue;
        m->dx += s.X; m->dy += s.Y; m->wheel += s.Z ? (s.Z > 0 ? 1 : -1) : 0;
        ex_btn = (ex_btn & ~3) | (s.L ? 1 : 0) | (s.R ? 2 : 0);
        got = 1;
    }
    for (int i = 0; i < nap; i++) {
        APSTATE s;
        if (aps[i]->Get(aps[i], &s)) continue;
        APMODE *md = aps[i]->Mode;
        uint64_t rx = md->MaxX - md->MinX, ry = md->MaxY - md->MinY;
        if (!rx || !ry) continue;
        m->absolute = 1; m->ax = (int)((s.X - md->MinX) * gfx_w / (rx + 1)); m->ay = (int)((s.Y - md->MinY) * gfx_h / (ry + 1));
        ex_btn = (ex_btn & ~3) | (s.Btn & 1 ? 1 : 0) | (s.Btn & 2 ? 2 : 0);
        got = 1;
    }
    m->btn = ex_btn;
    return got;
}
static void efi_setup(BootInfo *bi) {
    ST = (EFI_ST *)bi->efi_st; BS = ST->BS;
    BS->Watchdog(0, 0, 0, 0);
    if (ST->ConOut) ST->ConOut->EnableCursor(ST->ConOut, 0);
    // GOP
    if (BS->LocateProtocol(&G_GOP, 0, (void **)&gop) == 0 && gop) {
        uint32_t best = 0xFFFFFFFF; uint64_t bs_area = 0;
        for (uint32_t i = 0; i < gop->Mode->Max; i++) {
            UINTN sz; GOPINFO *inf;
            if (gop->Query(gop, i, &sz, &inf)) continue;
            if (inf->PixelFormat > 1) continue;
            if (inf->HRes > 3840 || inf->VRes > 2160) continue;
            uint64_t a = (uint64_t)inf->HRes * inf->VRes;
            if (a > bs_area) { bs_area = a; best = i; }
        }
        if (best != 0xFFFFFFFF && best != gop->Mode->Mode) gop->SetMode(gop, best);
        GOPINFO *inf = gop->Mode->Info;
        bi->fb_w = inf->HRes; bi->fb_h = inf->VRes; bi->fb_pitch = inf->PPS * 4; bi->fb_base = gop->Mode->FbBase;
        if (inf->PixelFormat == 0) { bi->rs = 0; bi->gs = 8; bi->bs = 16; }
        else if (inf->PixelFormat == 1) { bi->rs = 16; bi->gs = 8; bi->bs = 0; }
        else { bi->rs = 16; bi->gs = 8; bi->bs = 0; bi->blt_only = 1; bi->fb_pitch = bi->fb_w * 4; }
    }
    // girdi
    if (BS->HandleProtocol(ST->cih, &G_TINX, (void **)&tinx)) tinx = 0;
    tin = ST->ConIn;
    void **hs; UINTN n;
    if (BS->LocateHandleBuffer(2, &G_SP, 0, &n, &hs) == 0) for (UINTN i = 0; i < n && nsp < 8; i++) {
        SP *p; if (BS->HandleProtocol(hs[i], &G_SP, (void **)&p) == 0 && p) { p->Reset(p, 0); sps[nsp++] = p; } }
    if (BS->LocateHandleBuffer(2, &G_AP, 0, &n, &hs) == 0) for (UINTN i = 0; i < n && nap < 4; i++) {
        AP *p; if (BS->HandleProtocol(hs[i], &G_AP, (void **)&p) == 0 && p) { p->Reset(p, 0); aps[nap++] = p; } }
    // yigin
    UINTN pages = 65536;   // 256 MB
    uint64_t addr = 0;
    while (pages >= 6144) { if (BS->AllocPages(0, 2, pages, &addr) == 0) break; addr = 0; pages /= 2; }
    bi->heap_base = addr; bi->heap_size = addr ? pages * 4096 : 0;
    // TSC kalibrasyonu
    uint64_t a = rdtsc(); BS->Stall(20000); uint64_t b = rdtsc();
    tsc_per_ms = (b - a) / 20; if (!tsc_per_ms) tsc_per_ms = 2000000;
}

// ================= BIOS: CPU kurulumu, ACPI =================
extern const uint64_t isr_table[32];
static uint64_t gdt[3] = {0, 0x00AF9A000000FFFFull, 0x00CF92000000FFFFull};
static struct { uint64_t lo, hi; } idt[32];
void exc_handler(uint64_t *f) {
    static const char *nm[] = {"#DE bolme", "#DB", "NMI", "#BP", "#OF", "#BR", "#UD gecersiz komut", "#NM", "#DF cift hata", "", "#TS", "#NP", "#SS", "#GP koruma hatasi", "#PF sayfa hatasi",
                               "", "#MF", "#AC", "#MC", "#XM"};
    uint64_t cr2; asm volatile("mov %%cr2,%0" : "=r"(cr2));
    kpanic_screen(f[0] < 20 ? nm[f[0]] : "istisna", f[2], f[1], f[0] == 14 ? cr2 : f[3]);
}
static void bios_cpu_setup(void) {
    struct { uint16_t l; uint64_t b; } __attribute__((packed)) d = {sizeof gdt - 1, (uint64_t)gdt};
    asm volatile("lgdt %0\n pushq $0x08\n lea 1f(%%rip),%%rax\n pushq %%rax\n lretq\n1: mov $0x10,%%ax\n mov %%ax,%%ds\n mov %%ax,%%es\n mov %%ax,%%ss\n"
                 "xor %%eax,%%eax\n mov %%ax,%%fs\n mov %%ax,%%gs" ::"m"(d) : "rax", "memory");
    for (int i = 0; i < 32; i++) {
        uint64_t a = isr_table[i];
        idt[i].lo = (a & 0xFFFF) | (0x08ull << 16) | (0x8Eull << 40) | ((a >> 16 & 0xFFFF) << 48);
        idt[i].hi = a >> 32;
    }
    struct { uint16_t l; uint64_t b; } __attribute__((packed)) id = {sizeof idt - 1, (uint64_t)idt};
    asm volatile("lidt %0" ::"m"(id));
}
static void bios_fb_cache(uint64_t fb, uint64_t size) {
    uint32_t a, b, c, d; cpuid(1, &a, &b, &c, &d);
    int pat = (d >> 16) & 1;
    if (pat) { uint64_t v = 0x0007040100070406ull; asm volatile("wrmsr" ::"c"(0x277), "a"((uint32_t)v), "d"((uint32_t)(v >> 32))); }
    uint64_t cr3; asm volatile("mov %%cr3,%0" : "=r"(cr3));
    uint64_t *pdpt = (uint64_t *)(*(uint64_t *)(cr3 & ~0xFFFul) & ~0xFFFul);
    for (uint64_t p = fb & ~0x1FFFFFul; p < fb + size && p < (4ull << 30); p += 0x200000) {
        uint64_t *pd = (uint64_t *)(pdpt[p >> 30] & ~0xFFFul);
        uint64_t *e = &pd[(p >> 21) & 511];
        if (!(*e & 0x80)) continue;
        *e = (*e & ~0x1018ull) | (pat ? 0x1000 : 0x18);
    }
    asm volatile("wbinvd\n mov %0,%%cr3" ::"r"(cr3) : "memory");
}
static int acpi_pm1a, acpi_pm1b, acpi_slp_a = -1, acpi_slp_b, acpi_smi, acpi_en;
static int sig_eq(const uint8_t *p, const char *s, int n) { for (int i = 0; i < n; i++) if (p[i] != (uint8_t)s[i]) return 0; return 1; }
static void acpi_find(void) {
    uint8_t *rsdp = 0;
    uintptr_t bda = 0x40E; uint32_t ebda = (uint32_t)(*(volatile uint16_t *)bda) << 4;
    for (uint32_t a = ebda; a && a < ebda + 1024 && !rsdp; a += 16) if (sig_eq((uint8_t *)(uintptr_t)a, "RSD PTR ", 8)) rsdp = (uint8_t *)(uintptr_t)a;
    for (uint32_t a = 0xE0000; a < 0x100000 && !rsdp; a += 16) if (sig_eq((uint8_t *)(uintptr_t)a, "RSD PTR ", 8)) rsdp = (uint8_t *)(uintptr_t)a;
    if (!rsdp) return;
    uint8_t *rsdt = (uint8_t *)(uintptr_t)*(uint32_t *)(rsdp + 16);
    uint32_t n = (*(uint32_t *)(rsdt + 4) - 36) / 4;
    for (uint32_t i = 0; i < n; i++) {
        uint8_t *t = (uint8_t *)(uintptr_t)((uint32_t *)(rsdt + 36))[i];
        if (!sig_eq(t, "FACP", 4)) continue;
        acpi_smi = *(uint32_t *)(t + 48); acpi_en = t[52];
        acpi_pm1a = *(uint32_t *)(t + 64); acpi_pm1b = *(uint32_t *)(t + 68);
        uint8_t *dsdt = (uint8_t *)(uintptr_t)*(uint32_t *)(t + 40);
        uint32_t len = *(uint32_t *)(dsdt + 4);
        for (uint32_t k = 36; k + 8 < len; k++) if (sig_eq(dsdt + k, "_S5_", 4) && dsdt[k + 4] == 0x12) {
            uint8_t *p = dsdt + k + 5; p += ((*p & 0xC0) >> 6) + 1; p++;      // PkgLength, NumElements
            if (*p == 0x0A) p++; acpi_slp_a = *p++;
            if (*p == 0x0A) p++; acpi_slp_b = *p;
            break;
        }
        break;
    }
}
void plat_shutdown(void) {
    if (g_platform == 2) { if (H && H->shutdown) H->shutdown(0); for (;;); }
    if (g_platform == 1) { ST->RT->Reset(2, 0, 0, 0); for (;;) asm volatile("hlt"); }
    outw(0x604, 0x2000); outw(0xB004, 0x2000); outw(0x4004, 0x3400);
    acpi_find();
    if (acpi_pm1a && acpi_slp_a >= 0) {
        if (!(inw(acpi_pm1a) & 1) && acpi_smi && acpi_en) { outb(acpi_smi, acpi_en); for (int i = 0; i < 3000000 && !(inw(acpi_pm1a) & 1); i++) asm volatile("pause"); }
        outw(acpi_pm1a, (acpi_slp_a << 10) | (1 << 13));
        if (acpi_pm1b) outw(acpi_pm1b, (acpi_slp_b << 10) | (1 << 13));
    }
    for (;;) asm volatile("cli; hlt");
}
void plat_reboot(void) {
    if (g_platform == 2) { if (H && H->shutdown) H->shutdown(1); for (;;); }
    if (g_platform == 1) { ST->RT->Reset(0, 0, 0, 0); for (;;) asm volatile("hlt"); }
    for (int i = 0; i < 100000 && (inb(0x64) & 2); i++);
    outb(0x64, 0xFE);
    for (int i = 0; i < 1000000; i++) asm volatile("pause");
    outb(0xCF9, 0x06);
    for (int i = 0; i < 1000000; i++) asm volatile("pause");
    struct { uint16_t l; uint64_t b; } __attribute__((packed)) z = {0, 0};
    asm volatile("lidt %0; int3" ::"m"(z));
    for (;;) asm volatile("hlt");
}
static uint8_t cmos(int r) { outb(0x70, r); return inb(0x71); }
static void tz_apply(TimeInfo *t) {
    int hh = t->hour + g_tz_hours, dd = 0;
    while (hh >= 24) { hh -= 24; dd++; }
    while (hh < 0) { hh += 24; dd--; }
    t->hour = hh;
    if (dd) { t->day += dd; if (t->day > 28) t->day = 28; if (t->day < 1) t->day = 1; }
}
void plat_get_time(TimeInfo *t) {
    if (g_platform == 2) { uint64_t s = plat_ms() / 1000; t->year = 2026; t->mon = 12; t->day = 13; t->hour = 12 + (s / 3600) % 12; t->min = (s / 60) % 60; t->sec = s % 60; return; }
    if (g_platform == 1) {
        uint8_t et[24] = {0}; uint8_t cap[16];
        EFI_STATUS (EFIAPI *gt)(void *, void *) = (void *)ST->RT->f[0];
        if (gt(et, cap) == 0) {
            t->year = *(uint16_t *)et; t->mon = et[2]; t->day = et[3]; t->hour = et[4]; t->min = et[5]; t->sec = et[6];
            tz_apply(t); return;
        }
    }
    for (int i = 0; i < 100000 && (cmos(0x0A) & 0x80); i++);
    int s = cmos(0), m = cmos(2), h = cmos(4), d = cmos(7), mo = cmos(8), y = cmos(9), b = cmos(0x0B);
    if (!(b & 4)) {
#define BCD(x) (((x) & 15) + ((x) >> 4) * 10)
        s = BCD(s); m = BCD(m); d = BCD(d); mo = BCD(mo); y = BCD(y); h = BCD(h & 0x7F) | (h & 0x80);
    }
    if (!(b & 2) && (h & 0x80)) h = ((h & 0x7F) % 12) + 12;
    h &= 0x7F;
    t->sec = s; t->min = m; t->hour = h; t->day = d; t->mon = mo; t->year = 2000 + y;
    tz_apply(t);
}

// ================= ortak =================
void plat_init(BootInfo *bi) {
    BI = *bi; g_platform = bi->platform; H = bi->host;
    if (g_platform == 0) {
        bios_cpu_setup();
        outb(0x61, inb(0x61) & 0xFC); outb(0x43, 0xB0); outb(0x42, 11932 & 255); outb(0x42, 11932 >> 8);
        uint8_t v = inb(0x61) & 0xFC; outb(0x61, v); outb(0x61, v | 1);
        uint64_t a = rdtsc(), b = a; int ok = 0;
        for (long i = 0; i < 200000000; i++) if (inb(0x61) & 0x20) { b = rdtsc(); ok = 1; break; }
        if (ok) tsc_per_ms = (b - a) * 1193182 / (11932 * 1000ull); if (!tsc_per_ms) tsc_per_ms = 2000000;
        bios_fb_cache(bi->fb_base, (uint64_t)bi->fb_pitch * bi->fb_h);
        ps2_init();
        usb_init();
    } else if (g_platform == 1) {
        g_layout = 0;
    } else { g_layout = 0; }
    tsc0 = rdtsc();
}
void plat_efi_prepare(BootInfo *bi) { efi_setup(bi); }
int plat_poll_key(KeyEvent *k) {
    if (g_platform == 2) { uint32_t a, b; if (H->poll_key(&a, &b)) { k->key = a; k->mods = b; return 1; } return 0; }
    if (g_platform == 1) return efi_poll_key(k);
    ps2_pump();
    usb_poll();
    if (kq_h == kq_t) return 0;
    *k = kq[kq_h]; kq_h = (kq_h + 1) & 31; return 1;
}
int plat_poll_mouse(MouseEvt *m) {
    if (g_platform == 2) {
        int x, y, b, w; if (!H->poll_mouse(&x, &y, &b, &w)) return 0;
        memset(m, 0, sizeof *m); m->absolute = 1; m->ax = x; m->ay = y; m->btn = b; m->wheel = w; return 1;
    }
    if (g_platform == 1) return efi_poll_mouse(m);
    ps2_pump();
    usb_poll();
    int have = 0;
    if (mbq_h != mbq_t) { mbtn_rep = mbq[mbq_h]; mbq_h = (mbq_h + 1) & 31; have = 1; }
    if (!have && !mdirty) return 0;
    *m = macc; m->btn = mbtn_rep; m->absolute = 0; m->ax = 0; m->ay = 0;
    memset(&macc, 0, sizeof macc); mdirty = 0; return 1;
}
void plat_frame_hook(int n) { if (g_platform == 2 && H->frame) H->frame(n); }
