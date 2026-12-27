#include "kdefs.h"

extern const AppDef app_notepad, app_calc, app_paint, app_term, app_files, app_snake, app_settings, app_system, app_mines;
const AppDef *g_apps[APP_COUNT] = {&app_notepad, &app_calc, &app_paint, &app_term, &app_files, &app_snake, &app_settings, &app_system, &app_mines};
extern char _end[];
static BootInfo G;

static double dsin(double x) {
    const double PI = 3.14159265358979323846;
    while (x > PI) x -= 2 * PI; while (x < -PI) x += 2 * PI;
    double t = x, s = x, x2 = x * x;
    for (int i = 1; i < 10; i++) { t *= -x2 / ((2 * i) * (2 * i + 1)); s += t; }
    return s;
}

void kpanic_screen(const char *msg, uint64_t a, uint64_t b, uint64_t c) {
    if (gfx_w) {
        gfx_clip_reset(); gfx_fill(0, 0, gfx_w, gfx_h, RGB(0x90, 0x10, 0x10));
        char t[120]; int sc = gfx_h >= 1300 ? 2 : 1;
        gfx_text(40, 40, "ABRA OS - ÇEKİRDEK HATASI", RGB(255, 255, 255), sc * 2);
        gfx_text(40, 40 + CH(sc) * 3, msg, RGB(255, 255, 200), sc);
        ksnprintf(t, sizeof t, "RIP=%016llx  HATA=%llx  EK=%016llx", a, b, c); gfx_text(40, 40 + CH(sc) * 5, t, RGB(255, 255, 255), sc);
        gfx_text(40, 40 + CH(sc) * 7, "Bilgisayarı kapatıp yeniden başlatın.", RGB(255, 255, 255), sc);
        gfx_present();
    }
    for (;;) asm volatile("cli; hlt");
}

static double ssqrt(double x) { if (x <= 0) return 0; double g = x > 1 ? x : 1; for (int i = 0; i < 24; i++) g = 0.5 * (g + x / g); return g; }
static double splash_A(double xn, double yn) {
    if (yn < -0.60 || yn > 0.50) return 0;
    double oh = 0.56 * (yn + 0.60) / 1.10, ax = xn < 0 ? -xn : xn;
    if (ax > oh) return 0;
    double ih = (yn + 0.28) * (0.30 / 0.78);
    if (ax < ih && !(yn >= 0.10 && yn <= 0.235)) return 0;
    return 1;
}
static void splash_logo(int lx, int ly, int R, uint64_t t) {
    double pulse = 0.78 + 0.22 * dsin((double)t / 280.0);
    double dR = R, th = dR * 0.105; if (th < 2) th = 2;
    double dxd = 0.927 * dR, dyd = -0.375 * dR, rd = dR * 0.10;
    int x0 = lx - R * 2, x1 = lx + R * 2, y0 = ly - R * 2, y1 = ly + R * 2;
    if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0; if (x1 > gfx_w) x1 = gfx_w; if (y1 > gfx_h) y1 = gfx_h;
    for (int py = y0; py < y1; py++) for (int px = x0; px < x1; px++) {
        double dx = px + 0.5 - lx, dy = py + 0.5 - ly;
        double dist = ssqrt(dx * dx + dy * dy);
        double tt = (py + 0.5 - (ly - dR)) / (2 * dR); if (tt < 0) tt = 0; if (tt > 1) tt = 1;
        uint32_t col = gfx_mix(0x6EC4FF, 0xA56BFF, (uint32_t)(tt * 256));
        double al = 0;
        double dd = dist - dR; if (dd < 0) dd = -dd;
        if (dd < dR * 0.9) { double g = 1.0 - dd / (dR * 0.9); al = g * g * 96 * pulse; }
        double cr = th * 0.5 + 0.5 - dd;
        if (cr > 0) { if (cr > 1) cr = 1; int gap = dx > 0 && dy > -1.88 * dx && dy < 0.70 * dx; if (!gap) { double a2 = cr * 255; if (a2 > al) al = a2; } }
        double ddx = dx - dxd, ddy = dy - dyd; double cd = rd + 0.5 - ssqrt(ddx * ddx + ddy * ddy);
        if (cd > 0) { if (cd > 1) cd = 1; al = cd * 255; col = 0xF2F7FF; }
        if (dist < dR * 0.98) {
            double c = 0; for (int sy = 0; sy < 2; sy++) for (int sx = 0; sx < 2; sx++) c += splash_A((dx - 0.25 + sx * 0.5) / dR, (dy - 0.25 + sy * 0.5) / dR);
            if (c > 0) { double a2 = c * 0.25 * 240; if (a2 > al) { al = a2; col = 0xF2F7FF; } }
        }
        if (al > 0) gfx_px(px, py, col, (int)(al > 255 ? 255 : al));
    }
}
static void splash(void) {
    int cx = gfx_w / 2, cy = gfx_h * 2 / 5, r = gfx_h * 10 / 100, sc = g_scale * 2;
    uint64_t t0 = plat_ms(), last = 0; int f = 0;
    static const char *steps[] = {"Bellek hazır", "Ekran hazır", "Klavye ve fare hazır", "Ağ hazır", "Masaüstü başlatılıyor"};
    for (;;) {
        uint64_t t = plat_ms() - t0; if (t > 2400) break;
        if (t - last < 25 && f) { plat_idle(); continue; }
        last = t; f++;
        gfx_clip_reset(); gfx_mark_all(); gfx_fill(0, 0, gfx_w, gfx_h, RGB(0x06, 0x0B, 0x18));
        gfx_circle(cx, cy, gfx_h * 55 / 100, 0x1A3A8A, 10);
        gfx_circle(cx, cy, gfx_h * 42 / 100, 0x1F4FA8, 12);
        gfx_circle(cx, cy, gfx_h * 30 / 100, 0x2A62C8, 14);
        gfx_circle(cx, cy, gfx_h * 20 / 100, 0x3B7AE0, 16);
        splash_logo(cx, cy, r, t);
        const char *m = "ABRA OS BAŞLATILIYOR";
        int my = cy + r + S(100);
        gfx_text(cx - gfx_text_w(m, sc) / 2 + S(2), my + S(2), m, RGB(0x04, 0x08, 0x14), sc);
        gfx_text(cx - gfx_text_w(m, sc) / 2, my, m, RGB(0xF2, 0xF6, 0xFF), sc);
        int st = (int)(t / 480); if (st > 4) st = 4;
        int sy = my + CH(sc) + S(26);
        gfx_text(cx - gfx_text_w(steps[st], g_scale) / 2, sy, steps[st], RGB(0x7F, 0xB6, 0xFF), g_scale);
        int bw = gfx_w / 4, bh = S(8), bx = cx - bw / 2, by = sy + CH(g_scale) + S(22);
        gfx_rrect(bx, by, bw, bh, bh / 2, RGB(0x20, 0x2C, 0x4A), RGB(0x20, 0x2C, 0x4A), 255);
        int fw = (bw - S(4)) * (int)t / 2400; if (fw > S(8)) gfx_rrect(bx + S(2), by + S(2), fw, bh - S(4), (bh - S(4)) / 2, RGB(0x6C, 0x97, 0xFF), RGB(0x9B, 0x6B, 0xFF), 255);
        gfx_present();
        plat_frame_hook(-1);
    }
}

void kernel_main(BootInfo *bi) {
    g_platform = bi->platform;
    if (!bi->heap_size || (!bi->fb_base && !bi->blt_only)) for (;;) asm volatile("cli; hlt");
    heap_init((void *)(uintptr_t)bi->heap_base, bi->heap_size);
    plat_init(bi);
    gfx_init(bi);
    g_scale = gfx_h >= 2000 ? 3 : gfx_h >= 1300 ? 2 : 1;
    fs_init();
    net_init();
    splash();
    gui_launch(APP_NOTEPAD, "HELLO.TXT");
    gui_run();
}
void bios_entry_c(BootInfo *bi) {
    G = *bi;
    uint64_t end = ((uint64_t)(uintptr_t)_end + 0xFFF) & ~0xFFFull, rb = G.heap_base, re = G.heap_base + G.heap_size;
    if (G.platform != 2) {
        G.platform = 0;
        if (rb < end) rb = end;
        G.heap_base = rb; G.heap_size = re > rb ? re - rb : 0;
        if (G.heap_size > (1ull << 30)) G.heap_size = 1ull << 30;
    }
    kernel_main(&G);
}
void efi_entry_c(void *handle, void *st) {
    memset(&G, 0, sizeof G);
    G.magic = ABRA_MAGIC; G.platform = 1; G.efi_handle = (uint64_t)handle; G.efi_st = (uint64_t)st;
    plat_efi_prepare(&G);
    kernel_main(&G);
}
