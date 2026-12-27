#include "kdefs.h"

int g_scale = 1; uint32_t g_theme = 0;
typedef struct {
    uint32_t c0, c1, c2;       // duvar kagidi gradyani
    uint32_t accent;           // vurgu
    uint32_t title0, title1;   // baslik cubugu gradyani
    uint32_t frame;            // pencere cercevesi
    uint32_t date;             // tarih metni rengi
} Theme;
static const Theme thms[4] = {
    {0x101747, 0x1C4C9E, 0x2F86DD, 0x4C86EC, 0x4E86E8, 0x2856C0, 0x16245A, 0xE9DE9A}, // Okyanus
    {0x0B2B23, 0x13654B, 0x2CA86C, 0x34A86B, 0x3FAE77, 0x1B7550, 0x103B30, 0xE6E4A0}, // Orman
    {0x2A1450, 0x6B2A6C, 0xD25C74, 0xE06A8A, 0xC66394, 0x7A357C, 0x3A1C50, 0xF2D6B0}, // Gun Batimi
    {0x161B27, 0x2D3648, 0x5A6882, 0x64769A, 0x6B7C9C, 0x3A475E, 0x1B2232, 0xD8DEEA}, // Grafit
};
#define MAXW 16
static Window *z[MAXW]; static int nz;
static int mx, my, mbtn, menu_open, cascade;
static int ix0, iy0, ix1, iy1;           // gecersiz bolge
static int drag, drag_ox, drag_oy, drag_w0, drag_h0; static Window *dwin;
static uint64_t last_title_click; static Window *last_title_win;
uint64_t gui_now(void) { return plat_ms(); }
int app_count(void) { return APP_COUNT; }
const AppDef *app_def(int i) { return g_apps[i]; }

#define TBH S(34)
#define BD  S(2)
#define TBR S(30)
void gui_inv_rect(int x, int y, int w, int h) {
    if (x < 0) { w += x; x = 0; } if (y < 0) { h += y; y = 0; }
    if (x + w > gfx_w) w = gfx_w - x; if (y + h > gfx_h) h = gfx_h - y;
    if (w <= 0 || h <= 0) return;
    if (ix1 <= ix0) { ix0 = x; iy0 = y; ix1 = x + w; iy1 = y + h; return; }
    if (x < ix0) ix0 = x; if (y < iy0) iy0 = y; if (x + w > ix1) ix1 = x + w; if (y + h > iy1) iy1 = y + h;
}
void gui_invalidate(void) { ix0 = 0; iy0 = 0; ix1 = gfx_w; iy1 = gfx_h; }
void gui_inv_win(Window *w) { gui_inv_rect(w->x, w->y, w->w, w->h); }
void gui_set_title(Window *w, const char *t) { strncpy_s(w->title, t, sizeof w->title); gui_inv_win(w); }
void gui_set_scale(int s) { g_scale = s < 1 ? 1 : s > 4 ? 4 : s; gui_invalidate(); }
void gui_set_theme(int t) { g_theme = t & 3; gui_invalidate(); }
void client_rect(const Window *w, int *x, int *y, int *cw, int *ch) {
    *x = w->x + BD; *y = w->y + BD + TBR; *cw = w->w - 2 * BD; *ch = w->h - 2 * BD - TBR;
}
static int tb_top(void) { return gfx_h - TBH; }

Window *gui_launch(int app, const char *arg) {
    if (nz >= MAXW) return 0;
    const AppDef *a = g_apps[app];
    Window *w = kcalloc(sizeof(Window)); if (!w) return 0;
    w->app = a; w->w = S(a->defw) + 2 * BD; w->h = S(a->defh) + 2 * BD + TBR; w->alive = true;
    if (w->w > gfx_w - S(80)) w->w = gfx_w - S(80);
    if (w->h > gfx_h - TBH - S(20)) w->h = gfx_h - TBH - S(20);
    w->x = S(110) + (APP_COUNT * S(84) > gfx_h - TBH ? S(84) : 0) + (cascade % 8) * S(28); w->y = S(20) + (cascade % 8) * S(28); cascade++;
    if (w->x + w->w > gfx_w) w->x = gfx_w - w->w; if (w->y + w->h > tb_top()) w->y = tb_top() - w->h;
    if (w->x < 0) w->x = 0; if (w->y < 0) w->y = 0;
    strncpy_s(w->title, a->name, sizeof w->title);
    z[nz++] = w;
    if (a->init) a->init(w, arg);
    gui_invalidate();
    return w;
}
static void raise_win(Window *w) {
    int i; for (i = 0; i < nz && z[i] != w; i++);
    if (i == nz) return;
    for (; i < nz - 1; i++) z[i] = z[i + 1];
    z[nz - 1] = w; gui_inv_win(w);
}
static Window *top_win(void) { for (int i = nz - 1; i >= 0; i--) if (!z[i]->minimized) return z[i]; return 0; }
void gui_close(Window *w) {
    int i; for (i = 0; i < nz && z[i] != w; i++);
    if (i == nz) return;
    gui_inv_win(w);
    if (w->app->close) w->app->close(w);
    for (; i < nz - 1; i++) z[i] = z[i + 1];
    nz--; kfree(w); gui_invalidate();
    if (dwin == w) { dwin = 0; drag = 0; }
}
static int app_index(const AppDef *a) { for (int i = 0; i < APP_COUNT; i++) if (g_apps[i] == a) return i; return 0; }

// ---- uygulama simgeleri ----
static const uint32_t tile_top[APP_COUNT] = {0xF4F7FD, 0xF6D36B, 0xF8A9A9, 0x343C4E, 0xF5C657, 0x52D280, 0x4F5D78, 0xBE97F5, 0xEDA96F};
static const uint32_t tile_bot[APP_COUNT] = {0xBACDEA, 0xD89F3A, 0xE05E5E, 0x181D2A, 0xD99A2A, 0x22964A, 0x2A3448, 0x7E58CB, 0xB05E26};
static int isz, iox, ioy;
static inline int IX(int v) { return iox + v * isz / 48; }
static inline int IY(int v) { return ioy + v * isz / 48; }
static inline int IL(int v) { int r = v * isz / 48; return r < 1 ? 1 : r; }
static void irect(int x, int y, int w, int h, uint32_t c) { gfx_fill(IX(x), IY(y), IL(w), IL(h), c); }
static void iround(int x, int y, int w, int h, int r, uint32_t c0, uint32_t c1) { gfx_rrect(IX(x), IY(y), IL(w), IL(h), IL(r), c0, c1, 255); }
static void icirc(int cx, int cy, int r, uint32_t c) { gfx_circle(IX(cx), IY(cy), IL(r), c, 255); }
static void iline(int x0, int y0, int x1, int y1, int th, uint32_t c) { gfx_line(IX(x0), IY(y0), IX(x1), IY(y1), c, IL(th)); }
static void draw_app_icon(int app, int px, int py, int sz) {
    if (app < 0 || app >= APP_COUNT || sz <= 0) return;
    isz = sz; iox = px; ioy = py;
    gfx_rrect(px, py, sz, sz, sz * 7 / 48, tile_top[app], tile_bot[app], 255);
    gfx_rrect(px + sz / 12, py + sz / 24, sz - sz / 6, sz / 3, sz / 8, 0xFFFFFF, 0xFFFFFF, 16);
    switch (app) {
    case 0: // Not Defteri
        iround(13, 8, 22, 31, 2, 0xFFFFFF, 0xE6ECF6);
        irect(17, 14, 14, 2, 0x4C7BD9); irect(17, 19, 14, 2, 0x4C7BD9); irect(17, 24, 9, 2, 0x4C7BD9);
        iline(29, 35, 41, 17, 4, 0xF2A51E); iline(41, 17, 43, 12, 2, 0xE2603A);
        break;
    case 1: // Hesap Makinesi
        iround(11, 9, 26, 10, 2, 0x454B63, 0x2C3145);
        irect(15, 12, 16, 3, 0xCFE0FF);
        for (int r = 0; r < 3; r++) for (int c = 0; c < 3; c++) iround(12 + c * 9, 23 + r * 7, 6, 5, 1, 0x5D6880, 0x4A5468);
        iround(38, 23, 6, 5, 1, 0xE58A3A, 0xD8702A); iround(38, 30, 6, 5, 1, 0xE58A3A, 0xD8702A);
        break;
    case 2: // Boya
        icirc(23, 24, 15, 0xFFF6EE);
        icirc(16, 20, 3, 0xF2C14E); icirc(23, 15, 3, 0x5B8FF0); icirc(30, 19, 3, 0x58C27D); icirc(32, 28, 3, 0xE05070); icirc(24, 34, 3, 0x9B6BE0);
        iline(29, 35, 42, 21, 4, 0x6B4A2A); iline(42, 21, 44, 17, 3, 0x23232E);
        break;
    case 3: // Terminal
        iline(12, 15, 20, 23, 3, 0x58D07A); iline(20, 23, 12, 31, 3, 0x58D07A);
        iline(24, 31, 36, 31, 3, 0xC8D4EE);
        break;
    case 4: // Dosyalar
        iround(9, 12, 16, 8, 2, 0xF7D98A, 0xEFC25E);
        iround(9, 17, 30, 20, 3, 0xFDE9AE, 0xEEC15A);
        irect(12, 22, 24, 2, 0xFFF4CF);
        break;
    case 5: // Yilan
        iline(13, 14, 23, 14, 5, 0xC6F2D2); iline(23, 14, 23, 24, 5, 0xC6F2D2); iline(23, 24, 33, 24, 5, 0xC6F2D2); iline(33, 24, 33, 33, 5, 0xC6F2D2);
        icirc(34, 34, 4, 0xEAFBF0); icirc(36, 33, 1, 0x17331F);
        icirc(14, 33, 4, 0xE4483E); irect(14, 27, 1, 2, 0x6B3A1A);
        break;
    case 6: // Ayarlar
        {
            static const int dx8[8] = {10, 0, -10, 0, 7, -7, 7, -7}, dy8[8] = {0, 10, 0, -10, 7, 7, -7, -7};
            for (int k = 0; k < 8; k++) iline(24 + dx8[k] * 8 / 10, 24 + dy8[k] * 8 / 10, 24 + dx8[k] * 16 / 10, 24 + dy8[k] * 16 / 10, 6, 0xE3E9F4);
            icirc(24, 24, 12, 0xE3E9F4); icirc(24, 24, 5, 0x39465E);
        }
        break;
    case 7: // Sistem
        icirc(24, 24, 15, 0xF4EFFF);
        irect(22, 21, 4, 12, 0x6C4BC0); icirc(24, 16, 3, 0x6C4BC0);
        break;
    case 8: // Mayin Tarlasi
        iline(24, 25, 24, 9, 3, 0x241A1A); iline(24, 25, 24, 41, 3, 0x241A1A); iline(8, 25, 40, 25, 3, 0x241A1A);
        iline(13, 14, 35, 36, 3, 0x241A1A); iline(35, 14, 13, 36, 3, 0x241A1A);
        icirc(24, 25, 10, 0x241A1A); icirc(20, 21, 3, 0xF2A84A);
        break;
    }
}

// ---- duvar kagidi + logo + saat ----
static void aline(int x0, int y0, int x1, int y1, uint32_t c, int a) {
    int dx = x1 - x0, dy = y1 - y0; int ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy; int n = ax > ay ? ax : ay;
    if (n < 1) { gfx_px(x0, y0, c, a); return; }
    for (int i = 0; i <= n; i++) gfx_px(x0 + dx * i / n, y0 + dy * i / n, c, a);
}
static double qsqrt(double x) { if (x <= 0) return 0; double g = x > 1 ? x : 1; for (int i = 0; i < 24; i++) g = 0.5 * (g + x / g); return g; }
static double in_A(double xn, double yn) {
    if (yn < -0.60 || yn > 0.50) return 0;
    double oh = 0.56 * (yn + 0.60) / 1.10;
    double ax = xn < 0 ? -xn : xn;
    if (ax > oh) return 0;
    double ih = (yn + 0.28) * (0.30 / 0.78);
    if (ax < ih && !(yn >= 0.10 && yn <= 0.235)) return 0;
    return 1;
}
static void draw_logo(int lx, int ly, int R, uint32_t tint, int x0, int y0, int x1, int y1) {
    int bx0 = lx - R - R / 6, bx1 = lx + R + R / 6, by0 = ly - R - R / 6, by1 = ly + R + R / 6;
    if (bx0 < x0) bx0 = x0; if (bx1 > x1) bx1 = x1; if (by0 < y0) by0 = y0; if (by1 > y1) by1 = y1;
    if (bx0 >= bx1 || by0 >= by1) return;
    double dR = R, th = dR * 0.075; if (th < 1.5) th = 1.5;
    double rin = dR * 0.855, thin = dR * 0.05; if (thin < 1.2) thin = 1.2;
    double dx_dot = 0.927 * dR, dy_dot = -0.375 * dR, rdot = dR * 0.095;
    for (int py = by0; py < by1; py++) for (int px = bx0; px < bx1; px++) {
        double dx = px + 0.5 - lx, dy = py + 0.5 - ly;
        double dist = qsqrt(dx * dx + dy * dy);
        double cov = 0; int al = 0;
        double cr = th * 0.5 + 0.5 - (dist > dR ? dist - dR : dR - dist);
        if (cr > 0) {
            int gap = dx > 0 && dy > -1.88 * dx && dy < 0.70 * dx;
            if (!gap) { if (cr > 1) cr = 1; cov = cr; al = 52; }
        }
        double ci = thin * 0.5 + 0.5 - (dist > rin ? dist - rin : rin - dist);
        if (ci > 0 && dx > 0 && dy > 0.32 * dx && dy < 3.7 * dx) { if (ci > 1) ci = 1; if (ci > cov) { cov = ci; al = 50; } }
        double ddx = dx - dx_dot, ddy = dy - dy_dot;
        double cd = rdot + 0.5 - qsqrt(ddx * ddx + ddy * ddy);
        if (cd > 0) { if (cd > 1) cd = 1; if (cd > cov) { cov = cd; al = 88; } }
        if (cov <= 0) {
            double c = 0;
            for (int sy = 0; sy < 2; sy++) for (int sx = 0; sx < 2; sx++) c += in_A((dx - 0.25 + sx * 0.5) / dR, (dy - 0.25 + sy * 0.5) / dR);
            if (c > 0) { cov = c * 0.25; al = 74; }
        }
        if (cov > 0) gfx_px(px, py, tint, (int)(cov * al + 0.5));
    }
}
static void draw_wallpaper(void) {
    const Theme *th = &thms[g_theme & 3];
    int x0 = ix0 < 0 ? 0 : ix0, y0 = iy0 < 0 ? 0 : iy0, x1 = ix1 > gfx_w ? gfx_w : ix1, y1 = iy1 > gfx_h ? gfx_h : iy1;
    if (x0 >= x1 || y0 >= y1) return;
    int gw = gfx_w, gh = gfx_h;
    for (int y = y0; y < y1; y++) {
        int ty = (int)((long long)y * 78 / gh);
        int xp = (int)((long long)x0 * 58 / gw), acc = (int)((long long)x0 * 58 % gw);
        for (int x = x0; x < x1; x++) {
            int t = xp + ty; if (t > 136) t = 136;
            uint32_t col = t < 62 ? gfx_mix(th->c0, th->c1, (uint32_t)(t * 256 / 62)) : gfx_mix(th->c1, th->c2, (uint32_t)((t - 62) * 256 / 74));
            gfx_px(x, y, col, 255);
            acc += 58; if (acc >= gw) { acc -= gw; xp++; }
        }
    }
    for (int k = 0; k <= gw + gh; k += 92) {
        int sa = k - y1 + 1; if (sa < x0) sa = x0; int sb = k - y0; if (sb > x1) sb = x1;
        for (int x = sa; x < sb; x++) { int y = k - x; if (y >= y0 && y < y1) gfx_px(x, y, 0xFFFFFF, 9); }
    }
    for (int cy = y0 / 24; cy <= y1 / 24; cy++) for (int cx = x0 / 24; cx <= x1 / 24; cx++) {
        uint32_t h = ((uint32_t)cx * 73856093u) ^ ((uint32_t)cy * 19349663u); h ^= h >> 13; h *= 0x5bd1e995u; h ^= h >> 15;
        if ((h & 7) == 0) {
            int px = cx * 24 + (int)((h >> 8) % 20), py = cy * 24 + (int)((h >> 13) % 20);
            if (px >= x0 && px < x1 && py >= y0 && py < y1) gfx_px(px, py, 0xFFFFFF, 34 + (int)((h >> 18) & 31));
        }
    }
    draw_logo(gw * 74 / 100, gh * 41 / 100, gh * 25 / 100, 0xDCE9FF, x0, y0, x1, y1);
}
static const char *g_days[7] = {"Pazar", "Pazartesi", "Salı", "Çarşamba", "Perşembe", "Cuma", "Cumartesi"};
static const char *g_mons[12] = {"Ocak", "Şubat", "Mart", "Nisan", "Mayıs", "Haziran", "Temmuz", "Ağustos", "Eylül", "Ekim", "Kasım", "Aralık"};
static int weekday(int y, int m, int d) { static const int t[12] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4}; if (m < 3) y--; return (y + y / 4 - y / 100 + y / 400 + t[m < 1 ? 0 : (m > 12 ? 11 : m - 1)] + d) % 7; }
static void draw_clockwidget(void) {
    TimeInfo t; plat_get_time(&t);
    if (t.mon < 1) t.mon = 1; if (t.mon > 12) t.mon = 12;
    const Theme *th = &thms[g_theme & 3];
    int sc = g_scale * 3;
    char hm[12]; ksnprintf(hm, sizeof hm, "%02d:%02d", t.hour, t.min);
    int w = gfx_text_w(hm, sc), x = gfx_w - w - S(14), y = S(8);
    if (x < ix1 && x + w > ix0 && y < iy1 && y + CH(sc) + CH(g_scale) + S(4) > iy0) {
        uint32_t sh = gfx_mix(th->c0, 0x000000, 90);
        gfx_text(x + S(2), y + S(2), hm, sh, sc);
        gfx_text(x, y, hm, 0xFFFFFF, sc);
        char dt[64]; int wd = weekday(t.year, t.mon, t.day);
        ksnprintf(dt, sizeof dt, "%s, %d %s %d", g_days[wd], t.day, g_mons[t.mon - 1], t.year);
        gfx_text(gfx_w - gfx_text_w(dt, g_scale) - S(14), y + CH(sc) + S(3), dt, th->date, g_scale);
    }
}
static void icon_pos(int i, int *x, int *y) {
    int rows = (tb_top() - S(6)) / S(84); if (rows < 1) rows = 1;
    *x = S(16) + (i / rows) * S(84); *y = S(8) + (i % rows) * S(84);
}
static void draw_icons(void) {
    const Theme *th = &thms[g_theme & 3];
    for (int i = 0; i < APP_COUNT; i++) {
        int x, y; icon_pos(i, &x, &y); const AppDef *a = g_apps[i];
        gfx_rrect(x + S(2), y + S(4), S(48), S(48), S(7), 0x000000, 0x000000, 55);
        draw_app_icon(i, x, y, S(48));
        int tw = gfx_text_w(a->code, g_scale), tx = x + (S(48) - tw) / 2, ty = y + S(48) + S(4);
        gfx_text(tx + 1, ty + 1, a->code, gfx_mix(th->c0, 0x000000, 120), g_scale);
        gfx_text(tx, ty, a->code, 0xF2F6FF, g_scale);
    }
}

// ---- pencere ----
static void btn_center(const Window *w, int kind, int *cx, int *cy, int *r) {
    *r = S(8);
    *cy = w->y + BD + TBR / 2;
    int cclose = w->x + w->w - BD - S(15);
    *cx = cclose - (2 - kind) * S(22);
}
static void draw_window(Window *w, bool focus) {
    const Theme *th = &thms[g_theme & 3];
    int R = S(10);
    // golge: yalnizca pencere disinda kalan alt/sag seritler (hizli)
    gfx_rrect(w->x + S(4), w->y + w->h - S(2), w->w - S(2), S(8), S(6), 0x000000, 0x000000, 46);
    gfx_rrect(w->x + w->w - S(2), w->y + S(8), S(7), w->h - S(6), S(6), 0x000000, 0x000000, 46);
    gfx_rrect(w->x + S(3), w->y + w->h + S(4), w->w - S(8), S(8), S(4), 0x000000, 0x000000, 38);
    uint32_t fr = focus ? th->frame : 0x5C6782;
    gfx_rrect(w->x, w->y, w->w, w->h, R, fr, fr, 255);
    int tx, ty, cw, ch; client_rect(w, &tx, &ty, &cw, &ch);
    int rr = R - BD; if (rr < 0) rr = 0;
    gfx_rrect4(w->x + BD, w->y + BD, w->w - 2 * BD, TBR, rr, 0, focus ? th->title0 : 0x93A0BA, focus ? th->title1 : 0x77849F, 255);
    gfx_rrect4(tx, ty, cw, ch, 0, rr, C_WIN_BG, C_WIN_BG, 255);
    for (int k = 0; k < 3; k++) {
        int cx, cy, r; btn_center(w, k, &cx, &cy, &r);
        uint32_t col = k == 0 ? 0xF2C13E : k == 1 ? 0x48C05A : 0xE5483C;
        gfx_circle(cx, cy, r, col, 255);
        if (!focus) { for (int yy = cy - r; yy <= cy + r; yy++) for (int xx = cx - r; xx <= cx + r; xx++) gfx_px(xx, yy, th->frame, 80); }
        uint32_t gc = k == 1 ? 0x143A1E : (k == 2 ? 0x4A1210 : 0x4A3A10);
        if (k == 0) gfx_fill(cx - S(4), cy - S(1), S(8), S(2), gc);
        else if (k == 1) gfx_frame(cx - S(3), cy - S(3), S(6), S(6), gc, S(1) + 1);
        else { for (int t = 0; t < S(6); t++) { gfx_fill(cx - S(3) + t, cy - S(3) + t, S(1) + 1, S(1) + 1, gc); gfx_fill(cx + S(2) - t, cy - S(3) + t, S(1) + 1, S(1) + 1, gc); } }
    }
    int ai = app_index(w->app), ic = S(18), icx = w->x + BD + S(7), icy = w->y + BD + (TBR - ic) / 2;
    draw_app_icon(ai, icx, icy, ic);
    int tx0 = icx + ic + S(6), ty0 = w->y + BD + (TBR - CH(g_scale)) / 2;
    gfx_text(tx0 + 1, ty0 + 1, w->title, gfx_mix(th->title1, 0x000000, 90), g_scale);
    gfx_text(tx0, ty0, w->title, 0xFFFFFF, g_scale);
    gfx_clip_set(tx, ty, cw, ch);
    int sx0 = ix0 > tx ? ix0 : tx, sy0 = iy0 > ty ? iy0 : ty, sx1 = ix1 < tx + cw ? ix1 : tx + cw, sy1 = iy1 < ty + ch ? iy1 : ty + ch;
    if (sx1 > sx0 && sy1 > sy0) { gfx_clip_set(sx0, sy0, sx1 - sx0, sy1 - sy0); if (w->app->draw) w->app->draw(w, tx, ty, cw, ch); }
    gfx_clip_set(ix0, iy0, ix1 - ix0, iy1 - iy0);
    if (!w->maximized) {
        int gx = w->x + w->w - BD - S(5), gy = w->y + w->h - BD - S(5);
        for (int k = 0; k < 3; k++) aline(gx - S(3 + k * 4), gy, gx, gy - S(3 + k * 4), 0xFFFFFF, 135);
    }
}

// ---- gorev cubugu + baslat menusu ----
static void draw_taskbar(void) {
    const Theme *th = &thms[g_theme & 3];
    int y = tb_top();
    gfx_fill_a(0, y, gfx_w, TBH, 0x0A1230, 150);
    gfx_fill_a(0, y, gfx_w, 1, 0xFFFFFF, 28);
    int bh = TBH - S(12), by = y + S(6);
    gfx_rrect(S(6), by, S(74), bh, bh / 2, menu_open ? 0x7AA2FF : th->title0, menu_open ? 0x4A76E0 : th->title1, 255);
    int lcx = S(6) + S(14), lcy = by + bh / 2;
    gfx_circle(lcx, lcy, S(9), 0xFFFFFF, 42);
    gfx_glyph(lcx - CW(g_scale) / 2, lcy - CH(g_scale) / 2, 'A', 0xFFFFFF, g_scale);
    gfx_text(S(6) + S(27), by + (bh - CH(g_scale)) / 2, "ABRA", 0xFFFFFF, g_scale);
    int x = S(88);
    for (int i = 0; i < nz; i++) {
        int bw = S(136); if (x + bw > gfx_w - S(190)) break;
        bool act = (i == nz - 1) && !z[i]->minimized;
        if (act) gfx_rrect(x, by, bw, bh, S(6), th->title0, th->title1, 240);
        else gfx_rrect(x, by, bw, bh, S(6), 0x24346A, 0x1A2750, z[i]->minimized ? 170 : 225);
        draw_app_icon(app_index(z[i]->app), x + S(6), by + (bh - S(18)) / 2, S(18));
        char t[24]; strncpy_s(t, z[i]->title, 16);
        gfx_text(x + S(28), by + (bh - CH(g_scale)) / 2, t, z[i]->minimized ? 0xB8C4DC : 0xFFFFFF, g_scale);
        x += bw + S(4);
    }
    TimeInfo ti; plat_get_time(&ti);
    char dt[16], hm[16]; ksnprintf(dt, sizeof dt, "%02d.%02d.%04d", ti.day, ti.mon, ti.year); ksnprintf(hm, sizeof hm, "%02d:%02d", ti.hour, ti.min);
    int hx = gfx_w - S(10) - gfx_text_w(hm, g_scale), ty = y + (TBH - CH(g_scale)) / 2;
    gfx_text(hx, ty, hm, 0xFFFFFF, g_scale);
    gfx_text(hx - S(10) - gfx_text_w(dt, g_scale), ty, dt, th->date, g_scale);
}
static int menu_x(void) { return S(6); }
static int menu_w(void) { return S(264); }
static int menu_h(void) { return S(62) + APP_COUNT * S(32) + S(10) + 2 * S(32) + S(10); }
static int menu_y(void) { return tb_top() - menu_h() - S(4); }
static void menu_item_rect(int i, int *ix, int *iy, int *iw, int *ih) {
    int x = menu_x(), y = menu_y(), w = menu_w();
    if (i < APP_COUNT) { *ix = x + S(6); *iy = y + S(62) + i * S(32); *iw = w - S(12); *ih = S(30); return; }
    int k = i - APP_COUNT;
    *ix = x + S(6); *iy = y + S(62) + APP_COUNT * S(32) + S(10) + k * S(32); *iw = w - S(12); *ih = S(30);
}
static void draw_menu(void) {
    if (!menu_open) return;
    const Theme *th = &thms[g_theme & 3];
    int x = menu_x(), y = menu_y(), w = menu_w(), h = menu_h();
    gfx_rrect(x + S(2), y + S(6), w, h, S(14), 0x000000, 0x000000, 70);
    gfx_rrect(x, y, w, h, S(12), 0x4A5C8C, 0x2E3A62, 200);
    gfx_rrect(x + 1, y + 1, w - 2, h - 2, S(11), 0x0D1638, 0x080E26, 246);
    gfx_rrect(x + S(7), y + S(7), w - S(14), S(50), S(8), th->title0, th->title1, 255);
    int lcx = x + S(31), lcy = y + S(32);
    gfx_circle(lcx, lcy, S(13), 0xFFFFFF, 34);
    gfx_glyph(lcx - CW(g_scale) / 2, lcy - CH(g_scale) / 2, 'A', 0xFFFFFF, g_scale);
    gfx_text(x + S(52), y + S(12), "ABRA OS", 0xFFFFFF, g_scale);
    gfx_text(x + S(52), y + S(31), "sürüm " ABRA_VERSION, 0xDCE8FF, g_scale);
    for (int i = 0; i < APP_COUNT + 2; i++) {
        int ix, iy, iw, ih; menu_item_rect(i, &ix, &iy, &iw, &ih);
        bool hot = mx >= ix && mx < ix + iw && my >= iy && my < iy + ih;
        if (hot) gfx_rrect(ix, iy, iw, ih, S(6), th->title0, th->title1, 235);
        int ty = iy + (ih - CH(g_scale)) / 2;
        if (i < APP_COUNT) {
            draw_app_icon(i, ix + S(6), iy + (ih - S(18)) / 2, S(18));
            gfx_text(ix + S(32), ty, g_apps[i]->name, 0xFFFFFF, g_scale);
        } else {
            int cy = iy + ih / 2, ccx = ix + S(18);
            if (i == APP_COUNT) { gfx_circle(ccx, cy, S(6), 0xF2C13E, 255); gfx_circle(ccx, cy, S(2), 0x2A2208, 255); }
            else { gfx_circle(ccx, cy, S(6), 0xE5483C, 255); gfx_circle(ccx, cy, S(2), 0x3A0E0A, 255); }
            gfx_text(ix + S(32), ty, i == APP_COUNT ? "Yeniden Başlat" : "Kapat", 0xFFFFFF, g_scale);
        }
    }
    { int sx = x + S(12), sy = y + S(62) + APP_COUNT * S(32) + S(5); gfx_fill_a(sx, sy, w - S(24), 1, 0xFFFFFF, 44); }
}
static void render(void) {
    if (ix1 <= ix0) return;
    gfx_clip_set(ix0, iy0, ix1 - ix0, iy1 - iy0);
    draw_wallpaper();
    draw_clockwidget();
    draw_icons();
    Window *tw = top_win();
    for (int i = 0; i < nz; i++) if (!z[i]->minimized) draw_window(z[i], z[i] == tw);
    draw_taskbar(); draw_menu();
    gfx_clip_reset(); ix0 = iy0 = ix1 = iy1 = 0;
}

// ---- girdi ----
static bool in_rect(int x, int y, int rx, int ry, int rw, int rh) { return x >= rx && x < rx + rw && y >= ry && y < ry + rh; }
static void toggle_max(Window *w) {
    gui_inv_win(w);
    if (w->maximized) { w->x = w->rx; w->y = w->ry; w->w = w->rw; w->h = w->rh; w->maximized = false; }
    else { w->rx = w->x; w->ry = w->y; w->rw = w->w; w->rh = w->h; w->x = 0; w->y = 0; w->w = gfx_w; w->h = tb_top(); w->maximized = true; }
    gui_invalidate();
}
static void menu_click(int i) {
    menu_open = 0; gui_invalidate();
    if (i < APP_COUNT) gui_launch(i, 0);
    else if (i == APP_COUNT) plat_reboot();
    else plat_shutdown();
}
static void mouse_btn_event(int down) {
    uint64_t now = plat_ms();
    if (down) {
        if (menu_open) {
            int ix, iy, iw, ih;
            for (int i = 0; i < APP_COUNT + 2; i++) { menu_item_rect(i, &ix, &iy, &iw, &ih); if (in_rect(mx, my, ix, iy, iw, ih)) { menu_click(i); return; } }
            menu_open = 0; gui_invalidate();
            if (my >= tb_top()) return;
        }
        if (my >= tb_top()) {                       // gorev cubugu
            if (mx < S(88)) { menu_open = !menu_open; gui_invalidate(); return; }
            int x = S(88);
            for (int i = 0; i < nz; i++) {
                int bw = S(136); if (x + bw > gfx_w - S(190)) break;
                if (mx >= x && mx < x + bw) {
                    Window *w = z[i];
                    if (w->minimized) { w->minimized = false; raise_win(w); }
                    else if (i == nz - 1) w->minimized = true; else raise_win(w);
                    gui_invalidate(); return;
                }
                x += bw + S(4);
            }
            return;
        }
        for (int i = nz - 1; i >= 0; i--) {
            Window *w = z[i]; if (w->minimized || !in_rect(mx, my, w->x, w->y, w->w, w->h)) continue;
            if (w != z[nz - 1]) { raise_win(w); gui_invalidate(); }
            int cx, cy, cw, ch; client_rect(w, &cx, &cy, &cw, &ch);
            int tcx, tcy, tr;
            btn_center(w, 2, &tcx, &tcy, &tr); if (in_rect(mx, my, tcx - S(10), tcy - S(10), S(20), S(20))) { gui_close(w); return; }
            btn_center(w, 1, &tcx, &tcy, &tr); if (in_rect(mx, my, tcx - S(10), tcy - S(10), S(20), S(20))) { toggle_max(w); return; }
            btn_center(w, 0, &tcx, &tcy, &tr); if (in_rect(mx, my, tcx - S(10), tcy - S(10), S(20), S(20))) { w->minimized = true; gui_invalidate(); return; }
            if (!w->maximized && in_rect(mx, my, w->x + w->w - BD - S(18), w->y + w->h - BD - S(18), S(18), S(18))) {
                drag = 2; dwin = w; drag_ox = mx; drag_oy = my; drag_w0 = w->w; drag_h0 = w->h; return;
            }
            if (my < cy) {
                if (last_title_win == w && now - last_title_click < 400) { toggle_max(w); last_title_win = 0; return; }
                last_title_win = w; last_title_click = now;
                if (!w->maximized) { drag = 1; dwin = w; drag_ox = mx - w->x; drag_oy = my - w->y; }
                return;
            }
            drag = 3; dwin = w;
            if (w->app->mouse) w->app->mouse(w, mx - cx, my - cy, mbtn, EV_DOWN, 0);
            return;
        }
        for (int i = 0; i < APP_COUNT; i++) { int x, y; icon_pos(i, &x, &y); if (in_rect(mx, my, x - S(3), y - S(2), S(54), S(72))) { gui_launch(i, 0); return; } }
    } else {
        if (drag == 3 && dwin) {
            int cx, cy, cw, ch; client_rect(dwin, &cx, &cy, &cw, &ch);
            if (dwin->app->mouse) dwin->app->mouse(dwin, mx - cx, my - cy, mbtn, EV_UP, 0);
        }
        drag = 0; dwin = 0;
    }
}
static void right_click(void) {
    for (int i = nz - 1; i >= 0; i--) {
        Window *w = z[i]; if (w->minimized || !in_rect(mx, my, w->x, w->y, w->w, w->h)) continue;
        int cx, cy, cw, ch; client_rect(w, &cx, &cy, &cw, &ch);
        if (w != z[nz - 1]) { raise_win(w); gui_invalidate(); }
        if (in_rect(mx, my, cx, cy, cw, ch) && w->app->mouse) w->app->mouse(w, mx - cx, my - cy, 2, EV_DOWN, 0);
        return;
    }
}
static void mouse_move_event(void) {
    if (!dwin || !drag) { if (menu_open) gui_inv_rect(menu_x(), menu_y(), menu_w(), menu_h()); return; }
    if (drag == 1) {
        gui_inv_win(dwin);
        dwin->x = mx - drag_ox; dwin->y = my - drag_oy;
        if (dwin->y < 0) dwin->y = 0; if (dwin->y > tb_top() - TBR) dwin->y = tb_top() - TBR;
        gui_inv_win(dwin);
    } else if (drag == 2) {
        gui_inv_win(dwin);
        dwin->w = drag_w0 + mx - drag_ox; dwin->h = drag_h0 + my - drag_oy;
        if (dwin->w < S(200)) dwin->w = S(200); if (dwin->h < S(120)) dwin->h = S(120);
        gui_inv_win(dwin);
    } else if (drag == 3) {
        int cx, cy, cw, ch; client_rect(dwin, &cx, &cy, &cw, &ch);
        if (dwin->app->mouse) dwin->app->mouse(dwin, mx - cx, my - cy, mbtn, EV_MOVE, 0);
    }
}
static void handle_key(const KeyEvent *k) {
    if ((k->mods & MOD_ALT) && k->key == K_F4) { Window *w = top_win(); if (w) gui_close(w); return; }
    if ((k->mods & MOD_ALT) && k->key == K_TAB) {
        for (int i = 0; i < nz - 1; i++) if (!z[i]->minimized) { raise_win(z[i]); break; }
        gui_invalidate(); return;
    }
    if (k->key == K_ESC && menu_open) { menu_open = 0; gui_invalidate(); return; }
    Window *w = top_win();
    if (w && w->app->key) w->app->key(w, k);
}

void gui_run(void) {
    int frame = 0; uint64_t last_tick = 0, last_i = 0;
    gui_invalidate();
    for (;;) {
        KeyEvent k; int n = 0;
        while (n++ < 16 && plat_poll_key(&k)) handle_key(&k);
        MouseEvt m;
        if (plat_poll_mouse(&m)) {
            int ox = mx, oy = my, ob = mbtn;
            if (m.absolute) { mx = m.ax; my = m.ay; }
            else { int sp = g_mouse_speed * (gfx_w >= 2500 ? 2 : 1); mx += m.dx * sp; my += m.dy * sp; }
            if (mx < 0) mx = 0; if (my < 0) my = 0; if (mx >= gfx_w) mx = gfx_w - 1; if (my >= gfx_h) my = gfx_h - 1;
            gfx_set_cursor(mx, my, g_scale >= 3 ? 3 : g_scale >= 2 ? 2 : 1);
            if (mx != ox || my != oy) mouse_move_event();
            if ((m.btn & 1) != (ob & 1)) { mbtn = m.btn; mouse_btn_event(m.btn & 1); }
            if ((m.btn & 2) && !(ob & 2)) { mbtn = m.btn; right_click(); }
            mbtn = m.btn;
            if (m.wheel) { Window *w = top_win(); if (w && w->app->mouse) { int cx, cy, cw, ch; client_rect(w, &cx, &cy, &cw, &ch); w->app->mouse(w, mx - cx, my - cy, mbtn, EV_WHEEL, m.wheel); } }
        }
        uint64_t now = plat_ms();
        if (now - last_tick >= 16) {
            last_tick = now;
            net_poll();
            for (int i = 0; i < nz; i++) if (z[i]->app->tick) z[i]->app->tick(z[i], now);
        }
        if (now - last_i >= 1000) {                // saat
            last_i = now;
            gui_inv_rect(gfx_w - S(260), 0, S(260), S(100));
            gui_inv_rect(gfx_w - S(190), tb_top(), S(190), TBH);
            for (int i = 0; i < nz; i++) if (z[i]->app->tick && z[i]->app == g_apps[APP_SYSTEM]) gui_inv_win(z[i]);
        }
        render();
        gfx_present();
        plat_frame_hook(frame++);
        plat_idle();
    }
}
