#include "kdefs.h"

int g_scale = 1; uint32_t g_theme = 0;
static const uint32_t themes[4] = {RGB(0x2E, 0x68, 0xC8), RGB(0x1F, 0x7A, 0x55), RGB(0x6A, 0x4F, 0xB3), RGB(0x4A, 0x55, 0x60)};
#define MAXW 16
static Window *z[MAXW]; static int nz;
static int mx, my, mbtn, menu_open, cascade;
static int ix0, iy0, ix1, iy1;           // gecersiz bolge
static int drag, drag_ox, drag_oy, drag_w0, drag_h0; static Window *dwin;
static uint64_t last_title_click; static Window *last_title_win;
uint64_t gui_now(void) { return plat_ms(); }
int app_count(void) { return APP_COUNT; }
const AppDef *app_def(int i) { return g_apps[i]; }

#define TB S(24)
#define BD S(2)
#define TBH S(30)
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
    *x = w->x + BD; *y = w->y + BD + TB; *cw = w->w - 2 * BD; *ch = w->h - 2 * BD - TB;
}
static int tb_top(void) { return gfx_h - TBH; }

Window *gui_launch(int app, const char *arg) {
    if (nz >= MAXW) return 0;
    const AppDef *a = g_apps[app];
    Window *w = kcalloc(sizeof(Window)); if (!w) return 0;
    w->app = a; w->w = S(a->defw) + 2 * BD; w->h = S(a->defh) + 2 * BD + TB; w->alive = true;
    if (w->w > gfx_w - S(80)) w->w = gfx_w - S(80);
    if (w->h > gfx_h - TBH - S(20)) w->h = gfx_h - TBH - S(20);
    w->x = S(110) + (APP_COUNT * S(84) > gfx_h - TBH ? S(84) : 0) + (cascade % 8) * S(28); w->y = S(24) + (cascade % 8) * S(28); cascade++;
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

// ---- cizim ----
static void draw_button(int x, int y, int s, int kind, uint32_t fg) {
    gfx_fill(x, y, s, s, RGB(0xE8, 0xEC, 0xF8)); gfx_frame(x, y, s, s, C_WIN_FRM, 1);
    int m = s / 4;
    if (kind == 0) gfx_fill(x + m, y + s - m - S(2), s - 2 * m, S(2), fg);
    else if (kind == 1) gfx_frame(x + m, y + m, s - 2 * m, s - 2 * m, fg, S(1) + (g_scale > 1));
    else { gfx_line(x + m, y + m, x + s - m - 1, y + s - m - 1, fg, S(1) + 1); gfx_line(x + s - m - 1, y + m, x + m, y + s - m - 1, fg, S(1) + 1); }
}
static void draw_window(Window *w, bool focus) {
    gfx_fill(w->x + S(4), w->y + S(4), w->w, w->h, RGB(0x10, 0x18, 0x30));          // golge
    gfx_fill(w->x, w->y, w->w, w->h, C_WIN_FRM);
    int tx, ty, cw, ch; client_rect(w, &tx, &ty, &cw, &ch);
    gfx_fill(w->x + BD, w->y + BD, w->w - 2 * BD, TB, focus ? C_TITLE : C_TITLE_IN);
    int bs = TB - S(4), by = w->y + BD + S(2);
    int bx = w->x + w->w - BD - S(3) - bs;
    draw_button(bx, by, bs, 2, C_TEXT); draw_button(bx - bs - S(3), by, bs, 1, C_TEXT); draw_button(bx - 2 * (bs + S(3)), by, bs, 0, C_TEXT);
    gfx_text(w->x + BD + S(8), w->y + BD + (TB - CH(1) * g_scale) / 2, w->title, RGB(255, 255, 255), g_scale);
    gfx_fill(tx, ty, cw, ch, C_WIN_BG);
    gfx_clip_set(tx, ty, cw, ch);
    // istemci cizimi icin kirli klip ile kesistir
    int sx0 = ix0 > tx ? ix0 : tx, sy0 = iy0 > ty ? iy0 : ty, sx1 = ix1 < tx + cw ? ix1 : tx + cw, sy1 = iy1 < ty + ch ? iy1 : ty + ch;
    if (sx1 > sx0 && sy1 > sy0) { gfx_clip_set(sx0, sy0, sx1 - sx0, sy1 - sy0); if (w->app->draw) w->app->draw(w, tx, ty, cw, ch); }
    gfx_clip_set(ix0, iy0, ix1 - ix0, iy1 - iy0);
    int g = S(14); gfx_fill(w->x + w->w - BD - g, w->y + w->h - BD - g, g, g, RGB(0x2A, 0x33, 0x50));
}
static void icon_pos(int i, int *x, int *y) {
    int rows = (gfx_h - TBH - S(14)) / S(84); if (rows < 1) rows = 1;
    *x = S(16) + (i / rows) * S(84); *y = S(14) + (i % rows) * S(84);
}
static void draw_icons(void) {
    for (int i = 0; i < APP_COUNT; i++) {
        int x, y; icon_pos(i, &x, &y); const AppDef *a = g_apps[i];
        int w = S(60), h = S(46);
        gfx_fill(x, y, w, h, a->color); gfx_frame(x, y, w, h, RGB(0x10, 0x18, 0x40), S(2));
        gfx_fill(x + S(2), y + S(2), w - S(4), S(2), RGB(255, 255, 255) & 0xDDDDDD);
        gfx_text(x + (w - gfx_text_w(a->code, g_scale)) / 2, y + h + S(2), a->code, RGB(0xE8, 0xF0, 0xFF), g_scale);
    }
}
static int menu_x(void) { return 0; }
static int menu_w(void) { return S(230); }
static int menu_h(void) { return (APP_COUNT + 3) * S(28) + S(8); }
static int menu_y(void) { return tb_top() - menu_h(); }
static void draw_taskbar(void) {
    int y = tb_top();
    gfx_fill(0, y, gfx_w, TBH, RGB(0x14, 0x1E, 0x4A)); gfx_hline(0, y, gfx_w, RGB(0x55, 0x70, 0xD0));
    gfx_fill(S(4), y + S(4), S(76), TBH - S(8), menu_open ? RGB(0x70, 0x90, 0xFF) : C_TITLE);
    gfx_text(S(4) + (S(76) - gfx_text_w("ABRA", g_scale)) / 2, y + (TBH - CH(g_scale)) / 2, "ABRA", RGB(255, 255, 255), g_scale);
    int x = S(92);
    for (int i = 0; i < nz; i++) {
        int bw = S(150);
        gfx_fill(x, y + S(4), bw, TBH - S(8), z[i]->minimized ? RGB(0x2B, 0x38, 0x70) : (i == nz - 1 ? RGB(0x4B, 0x68, 0xD0) : RGB(0x35, 0x48, 0x90)));
        char t[16]; strncpy_s(t, z[i]->title, 14);
        gfx_text(x + S(6), y + (TBH - CH(g_scale)) / 2, t, RGB(255, 255, 255), g_scale);
        x += bw + S(4);
        if (x + bw > gfx_w - S(100)) break;
    }
    TimeInfo t; plat_get_time(&t); char s[16]; ksnprintf(s, sizeof s, "%02d:%02d", t.hour, t.min);
    gfx_text(gfx_w - gfx_text_w(s, g_scale) - S(10), y + (TBH - CH(g_scale)) / 2, s, RGB(255, 255, 255), g_scale);
}
static const char *menu_item(int i) { return i < APP_COUNT ? g_apps[i]->name : i == APP_COUNT + 1 ? "Yeniden Başlat" : i == APP_COUNT + 2 ? "Kapat" : ""; }
static void draw_menu(void) {
    if (!menu_open) return;
    int x = menu_x(), y = menu_y(), w = menu_w(), h = menu_h();
    gfx_fill(x, y, w, h, RGB(0xE8, 0xEC, 0xF8)); gfx_frame(x, y, w, h, C_WIN_FRM, S(2));
    for (int i = 0; i < APP_COUNT + 3; i++) {
        int iy = y + S(4) + i * S(28);
        if (i == APP_COUNT) { gfx_hline(x + S(6), iy + S(13), w - S(12), RGB(0x80, 0x88, 0xA0)); continue; }
        bool hot = mx >= x && mx < x + w && my >= iy && my < iy + S(28);
        if (hot) gfx_fill(x + S(3), iy, w - S(6), S(28), C_TITLE);
        if (i < APP_COUNT) gfx_fill(x + S(10), iy + S(7), S(14), S(14), g_apps[i]->color);
        gfx_text(x + S(34), iy + (S(28) - CH(g_scale)) / 2, menu_item(i), hot ? RGB(255, 255, 255) : C_TEXT, g_scale);
    }
}
static void render(void) {
    if (ix1 <= ix0) return;
    gfx_clip_set(ix0, iy0, ix1 - ix0, iy1 - iy0);
    gfx_fill(0, 0, gfx_w, gfx_h, themes[g_theme]);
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
    else if (i == APP_COUNT + 1) plat_reboot();
    else if (i == APP_COUNT + 2) plat_shutdown();
}
static void mouse_btn_event(int down) {
    uint64_t now = plat_ms();
    if (down) {
        if (menu_open) {
            int x = menu_x(), y = menu_y(), w = menu_w();
            if (in_rect(mx, my, x, y, w, menu_h())) { int i = (my - y - S(4)) / S(28); if (i >= 0 && i < APP_COUNT + 3 && i != APP_COUNT) menu_click(i); return; }
            menu_open = 0; gui_invalidate();
            if (!in_rect(mx, my, 0, tb_top(), S(84), TBH)) { /* menu disina tiklama devam eder */ } else return;
        }
        if (my >= tb_top()) {                       // gorev cubugu
            if (mx < S(84)) { menu_open = !menu_open; gui_invalidate(); return; }
            int x = S(92);
            for (int i = 0; i < nz; i++) {
                if (mx >= x && mx < x + S(150)) {
                    Window *w = z[i];
                    if (w->minimized) { w->minimized = false; raise_win(w); }
                    else if (i == nz - 1) w->minimized = true; else raise_win(w);
                    gui_invalidate(); return;
                }
                x += S(154);
            }
            return;
        }
        for (int i = nz - 1; i >= 0; i--) {
            Window *w = z[i]; if (w->minimized || !in_rect(mx, my, w->x, w->y, w->w, w->h)) continue;
            if (w != z[nz - 1]) { raise_win(w); gui_invalidate(); }
            int cx, cy, cw, ch; client_rect(w, &cx, &cy, &cw, &ch);
            int g = S(14), bs = TB - S(4), bx = w->x + w->w - BD - S(3) - bs, by = w->y + BD + S(2);
            if (in_rect(mx, my, bx, by, bs, bs)) { gui_close(w); return; }
            if (in_rect(mx, my, bx - bs - S(3), by, bs, bs)) { toggle_max(w); return; }
            if (in_rect(mx, my, bx - 2 * (bs + S(3)), by, bs, bs)) { w->minimized = true; gui_invalidate(); return; }
            if (in_rect(mx, my, w->x + w->w - BD - g, w->y + w->h - BD - g, g, g) && !w->maximized) {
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
        for (int i = 0; i < APP_COUNT; i++) { int x, y; icon_pos(i, &x, &y); if (in_rect(mx, my, x, y, S(60), S(64))) { gui_launch(i, 0); return; } }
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
        if (dwin->y < 0) dwin->y = 0; if (dwin->y > tb_top() - TB) dwin->y = tb_top() - TB;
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
            for (int i = 0; i < nz; i++) if (z[i]->app->tick) z[i]->app->tick(z[i], now);
        }
        if (now - last_i >= 1000) {                // saat
            last_i = now; gui_inv_rect(gfx_w - S(110), tb_top(), S(110), TBH);
            for (int i = 0; i < nz; i++) if (z[i]->app->tick && z[i]->app == g_apps[APP_SYSTEM]) gui_inv_win(z[i]);
        }
        render();
        gfx_present();
        plat_frame_hook(frame++);
        plat_idle();
    }
}
