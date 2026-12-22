// Mayin Tarlasi
#include "kdefs.h"
#define MW 16
#define MH 12
#define NMINES 30
int abs_i(int v);
typedef struct { uint8_t mine[MH][MW], open[MH][MW], flag[MH][MW]; int state, placed, flags, opened; uint64_t t0, tend; uint32_t seed; int flagmode; } Mines;
static int mrnd(Mines *m, int n) { m->seed = m->seed * 1664525u + 1013904223u; return (m->seed >> 12) % n; }
static void mines_reset(Mines *m) { uint32_t s = m->seed; memset(m, 0, sizeof *m); m->seed = s + (uint32_t)plat_ms() + 1; }
static void mines_init(Window *w, const char *a) { Mines *m = kcalloc(sizeof *m); m->seed = 12345; mines_reset(m); w->st = m; }
static void mines_close(Window *w) { kfree(w->st); }
static int ncount(Mines *m, int x, int y) { int c = 0; for (int j = -1; j <= 1; j++) for (int i = -1; i <= 1; i++) { int xx = x + i, yy = y + j; if (xx >= 0 && yy >= 0 && xx < MW && yy < MH && m->mine[yy][xx]) c++; } return c; }
static void flood(Mines *m, int x, int y) {
    if (x < 0 || y < 0 || x >= MW || y >= MH || m->open[y][x] || m->flag[y][x]) return;
    m->open[y][x] = 1; m->opened++;
    if (!ncount(m, x, y)) for (int j = -1; j <= 1; j++) for (int i = -1; i <= 1; i++) flood(m, x + i, y + j);
}
static void do_open(Mines *m, int x, int y) {
    if (m->state > 1 || m->open[y][x] || m->flag[y][x]) return;
    if (!m->placed) {
        for (int k = 0; k < NMINES;) { int mx = mrnd(m, MW), my = mrnd(m, MH); if (m->mine[my][mx] || (abs_i(mx - x) <= 1 && abs_i(my - y) <= 1)) continue; m->mine[my][mx] = 1; k++; }
        m->placed = 1; m->state = 1; m->t0 = plat_ms();
    }
    if (m->mine[y][x]) { m->state = 3; m->tend = plat_ms(); return; }
    flood(m, x, y);
    if (m->opened == MW * MH - NMINES) { m->state = 2; m->tend = plat_ms(); }
}
int abs_i(int v) { return v < 0 ? -v : v; }
static void geom(Window *w, int cw, int ch, int *cs, int *ox, int *oy, int *hh) {
    *hh = CH(g_scale) + S(10); int a = cw / MW, b = (ch - *hh) / MH; *cs = a < b ? a : b; if (*cs < 8) *cs = 8;
    *ox = (cw - *cs * MW) / 2; *oy = *hh;
}
static const uint32_t ncol[9] = {0, 0x2030E0, 0x108040, 0xE02020, 0x101080, 0x801010, 0x108080, 0x000000, 0x606060};
static void mines_draw(Window *w, int x, int y, int cw, int ch) {
    Mines *m = w->st; int cs, ox, oy, hh; geom(w, cw, ch, &cs, &ox, &oy, &hh);
    gfx_fill(x, y, cw, ch, RGB(0xC0, 0xC8, 0xB8));
    uint64_t el = m->state == 0 ? 0 : ((m->state > 1 ? m->tend : plat_ms()) - m->t0) / 1000;
    char t[96]; ksnprintf(t, sizeof t, "Mayın: %d   Süre: %d   %s", NMINES - m->flags, (int)el, m->state == 2 ? "KAZANDINIZ! (R: yeni)" : m->state == 3 ? "PATLADI! (R: yeni)" : m->flagmode ? "[Bayrak modu: F]" : "Sağ tık: bayrak, R: yeni");
    gfx_text(x + S(6), y + S(4), t, C_TEXT, g_scale);
    for (int j = 0; j < MH; j++) for (int i = 0; i < MW; i++) {
        int px = x + ox + i * cs, py = y + oy + j * cs;
        if (m->open[j][i]) {
            gfx_fill(px, py, cs, cs, RGB(0xE8, 0xEC, 0xE0)); gfx_frame(px, py, cs, cs, RGB(0xA0, 0xA8, 0x98), 1);
            int c = ncount(m, i, j); if (c) { char d[2] = {'0' + c, 0}; gfx_text(px + (cs - CW(g_scale)) / 2, py + (cs - CH(g_scale)) / 2, d, ncol[c], g_scale); }
        } else {
            gfx_fill(px, py, cs, cs, RGB(0x70, 0x88, 0xC8)); gfx_frame(px, py, cs, cs, RGB(0x30, 0x40, 0x80), 1); gfx_fill(px + 1, py + 1, cs - 2, S(2), RGB(0xA0, 0xB8, 0xF0));
            if (m->flag[j][i]) { gfx_fill(px + cs / 2 - S(1), py + cs / 4, S(2), cs / 2, RGB(0, 0, 0)); gfx_fill(px + cs / 4, py + cs / 4, cs / 2, cs / 4, RGB(0xE0, 0x20, 0x20)); }
            if (m->state == 3 && m->mine[j][i] && !m->flag[j][i]) gfx_fill(px + cs / 4, py + cs / 4, cs / 2, cs / 2, RGB(0, 0, 0));
        }
    }
}
static void mines_mouse(Window *w, int mx, int my, int btn, int ev, int wheel) {
    if (ev != EV_DOWN) return; Mines *m = w->st; int x, y, cw, ch, cs, ox, oy, hh; client_rect(w, &x, &y, &cw, &ch); geom(w, cw, ch, &cs, &ox, &oy, &hh);
    int i = (mx - ox) / cs, j = (my - oy) / cs; if (mx < ox || my < oy || i >= MW || j >= MH) return;
    if (m->state > 1) return;
    if ((btn & 2) || m->flagmode) { if (!m->open[j][i]) { m->flag[j][i] ^= 1; m->flags += m->flag[j][i] ? 1 : -1; } }
    else do_open(m, i, j);
    gui_inv_win(w);
}
static void mines_key(Window *w, const KeyEvent *k) { Mines *m = w->st; if (k->key == 'r') mines_reset(m); else if (k->key == 'f') m->flagmode ^= 1; gui_inv_win(w); }
static void mines_tick(Window *w, uint64_t ms) { Mines *m = w->st; static uint64_t last; if (m->state == 1 && ms - last > 500) { last = ms; gui_inv_win(w); } }
const AppDef app_mines = {"Mayın Tarlası", "MIN", RGB(0xC0, 0x60, 0x30), 560, 480, mines_init, mines_draw, mines_key, mines_mouse, mines_tick, mines_close};
