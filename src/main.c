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

static void splash(void) {
    int cx = gfx_w / 2, cy = gfx_h * 2 / 5, r = gfx_h / 8, sc = g_scale * 2;
    uint64_t t0 = plat_ms(), last = 0; int f = 0;
    static const char *steps[] = {"Bellek hazır", "Ekran hazır", "Klavye ve fare hazır", "Dosya sistemi hazır", "Masaüstü başlatılıyor"};
    for (;;) {
        uint64_t t = plat_ms() - t0; if (t > 2400) break;
        if (t - last < 25 && f) { plat_idle(); continue; }
        last = t; f++;
        gfx_clip_reset(); gfx_fill(0, 0, gfx_w, gfx_h, RGB(0x12, 0x16, 0x20));
        double a = t / 450.0; int px[4], py[4];
        for (int i = 0; i < 4; i++) { double an = a + i * 1.5707963; px[i] = cx + (int)(r * dsin(an + 1.5707963)); py[i] = cy + (int)(r * dsin(an)); }
        for (int i = 0; i < 4; i++) gfx_line(px[i], py[i], px[(i + 1) & 3], py[(i + 1) & 3], RGB(0xC8, 0xD8, 0xFF), g_scale * 2);
        const char *m = "ABRA OS BAŞLATILIYOR";
        gfx_text(cx - gfx_text_w(m, sc) / 2, cy + r + CH(sc) * 2, m, RGB(255, 255, 255), sc);
        int st = t / 480; if (st > 4) st = 4;
        gfx_text(cx - gfx_text_w(steps[st], g_scale) / 2, cy + r + CH(sc) * 4, steps[st], RGB(0x90, 0xA0, 0xC0), g_scale);
        int bw = gfx_w / 4; gfx_frame(cx - bw / 2, cy + r + CH(sc) * 5 + CH(g_scale), bw, S(10), RGB(0x60, 0x70, 0x90), 1);
        gfx_fill(cx - bw / 2 + 2, cy + r + CH(sc) * 5 + CH(g_scale) + 2, (bw - 4) * (int)t / 2400, S(10) - 4, RGB(0x60, 0x90, 0xFF));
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
