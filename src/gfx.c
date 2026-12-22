#include "kdefs.h"
#include "font.h"

int gfx_w, gfx_h;
static uint32_t *back;          // sahne (cursor yok), yerel piksel bicimi
static uint8_t *fbmem;          // gercek FB ya da golge tampon
static uint32_t fbpitch;        // bayt
static int rs, gs, bs, blt_only;
static int cx0, cy0, cx1, cy1;  // klip [x0,x1)
static int dx0, dy0, dx1, dy1;  // kirli
static int cur_x, cur_y, cur_sc = 1, cur_ox, cur_oy, cur_osc = 1, cur_moved = 1;
extern void plat_gop_blt(void *buf, int x, int y, int w, int h, uint32_t pitch);

static inline uint32_t pack(uint32_t c) {
    return (((c >> 16) & 255) << rs) | (((c >> 8) & 255) << gs) | ((c & 255) << bs);
}
static inline uint32_t unpack(uint32_t p) {
    return (((p >> rs) & 255) << 16) | (((p >> gs) & 255) << 8) | ((p >> bs) & 255);
}

void gfx_init(BootInfo *bi) {
    gfx_w = bi->fb_w; gfx_h = bi->fb_h;
    rs = bi->rs; gs = bi->gs; bs = bi->bs; blt_only = bi->blt_only;
    back = kcalloc((size_t)gfx_w * gfx_h * 4);
    if (blt_only) { fbmem = kcalloc((size_t)gfx_w * gfx_h * 4); fbpitch = gfx_w * 4; }
    else { fbmem = (uint8_t *)(uintptr_t)bi->fb_base; fbpitch = bi->fb_pitch; }
    gfx_clip_reset(); dx0 = dy0 = 0; dx1 = gfx_w; dy1 = gfx_h;
}

void gfx_clip_set(int x, int y, int w, int h) {
    cx0 = x < 0 ? 0 : x; cy0 = y < 0 ? 0 : y;
    cx1 = x + w > gfx_w ? gfx_w : x + w; cy1 = y + h > gfx_h ? gfx_h : y + h;
}
void gfx_clip_reset(void) { cx0 = cy0 = 0; cx1 = gfx_w; cy1 = gfx_h; }

void gfx_mark(int x, int y, int w, int h) {
    if (x < cx0) { w -= cx0 - x; x = cx0; }
    if (y < cy0) { h -= cy0 - y; y = cy0; }
    if (x + w > cx1) w = cx1 - x;
    if (y + h > cy1) h = cy1 - y;
    if (w <= 0 || h <= 0) return;
    if (dx1 <= dx0) { dx0 = x; dy0 = y; dx1 = x + w; dy1 = y + h; return; }
    if (x < dx0) dx0 = x; if (y < dy0) dy0 = y;
    if (x + w > dx1) dx1 = x + w; if (y + h > dy1) dy1 = y + h;
}
void gfx_mark_all(void) { dx0 = 0; dy0 = 0; dx1 = gfx_w; dy1 = gfx_h; }

void gfx_fill(int x, int y, int w, int h, uint32_t rgb) {
    int x0 = x < cx0 ? cx0 : x, y0 = y < cy0 ? cy0 : y;
    int x1 = x + w > cx1 ? cx1 : x + w, y1 = y + h > cy1 ? cy1 : y + h;
    if (x0 >= x1 || y0 >= y1) return;
    uint32_t p = pack(rgb);
    for (int j = y0; j < y1; j++) {
        uint32_t *d = back + (size_t)j * gfx_w + x0; size_t n = x1 - x0;
        asm volatile("rep stosl" : "+D"(d), "+c"(n) : "a"(p) : "memory");
    }
    gfx_mark(x0, y0, x1 - x0, y1 - y0);
}
void gfx_hline(int x, int y, int w, uint32_t c) { gfx_fill(x, y, w, 1, c); }
void gfx_vline(int x, int y, int h, uint32_t c) { gfx_fill(x, y, 1, h, c); }
void gfx_frame(int x, int y, int w, int h, uint32_t c, int t) {
    gfx_fill(x, y, w, t, c); gfx_fill(x, y + h - t, w, t, c);
    gfx_fill(x, y, t, h, c); gfx_fill(x + w - t, y, t, h, c);
}
static inline void putpx(int x, int y, uint32_t p) {
    if (x >= cx0 && x < cx1 && y >= cy0 && y < cy1) back[(size_t)y * gfx_w + x] = p;
}
void gfx_line(int x0, int y0, int x1, int y1, uint32_t rgb, int th) {
    int dx = x1 > x0 ? x1 - x0 : x0 - x1, dy = y1 > y0 ? y0 - y1 : y1 - y0;   // dy <= 0
    int sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1, err = dx + dy;
    if (th < 1) th = 1;
    int lo = -(th / 2), n = 0;
    for (;;) {
        gfx_fill(x0 + lo, y0 + lo, th, th, rgb);
        if ((x0 == x1 && y0 == y1) || ++n > 20000) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

static int glyph_index(uint32_t cp) {
    if (cp >= 32 && cp < 127) return cp - 32;
    for (int i = 95; i < FONT_NGLYPH; i++) if (font_cp[i] == cp) return i;
    return '?' - 32;
}
void gfx_glyph(int x, int y, uint32_t cp, uint32_t rgb, int sc) {
    if (x >= cx1 || y >= cy1 || x + 9 * sc <= cx0 || y + 18 * sc <= cy0) return;
    const uint16_t *g = font_bits[glyph_index(cp)];
    uint32_t p = pack(rgb);
    for (int r = 0; r < FONT_H; r++) {
        uint16_t bits = g[r]; if (!bits) continue;
        for (int c = 0; c < FONT_W; c++) {
            if (!(bits & (1 << c))) continue;
            int px = x + c * sc, py = y + r * sc;
            for (int j = 0; j < sc; j++) for (int i = 0; i < sc; i++) putpx(px + i, py + j, p);
        }
    }
    gfx_mark(x, y, 9 * sc, 18 * sc);
}
void gfx_text(int x, int y, const char *s, uint32_t rgb, int sc) {
    int c;
    while ((c = utf8_decode(&s))) { gfx_glyph(x, y, c, rgb, sc); x += CW(sc); }
}
int gfx_text_w(const char *s, int sc) { int n = 0; while (utf8_decode(&s)) n++; return n * CW(sc); }

void gfx_blit(int dx, int dy, const uint32_t *src, int sw, int sh, int sx, int sy, int w, int h) {
    for (int j = 0; j < h; j++) {
        int y = dy + j, syy = sy + j;
        if (y < cy0 || y >= cy1 || syy < 0 || syy >= sh) continue;
        for (int i = 0; i < w; i++) {
            int x = dx + i, sxx = sx + i;
            if (x < cx0 || x >= cx1 || sxx < 0 || sxx >= sw) continue;
            back[(size_t)y * gfx_w + x] = pack(src[(size_t)syy * sw + sxx]);
        }
    }
    gfx_mark(dx, dy, w, h);
}
uint32_t gfx_get_pixel(int x, int y) { return unpack(back[(size_t)y * gfx_w + x]); }

// ---- imlec ----
static const char *cur_spr[19] = {
 "X           ","XX          ","XoX         ","XooX        ","XoooX       ","XooooX      ","XoooooX     ",
 "XooooooX    ","XoooooooX   ","XooooooooX  ","XoooooXXXXX ","XooXooX     ","XoX XooX    ","XX  XooX    ",
 "X    XooX   ","     XooX   ","      XooX  ","      XooX  ","       XX   " };
void gfx_set_cursor(int x, int y, int sc) {
    if (x == cur_x && y == cur_y && sc == cur_sc) return;
    if (!cur_moved) { cur_ox = cur_x; cur_oy = cur_y; cur_osc = cur_sc; }
    cur_x = x; cur_y = y; cur_sc = sc; cur_moved = 1;
}

static void copy_rect(int x0, int y0, int x1, int y1) {
    if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0; if (x1 > gfx_w) x1 = gfx_w; if (y1 > gfx_h) y1 = gfx_h;
    if (x0 >= x1 || y0 >= y1) return;
    for (int j = y0; j < y1; j++) {
        void *d = fbmem + (size_t)j * fbpitch + (size_t)x0 * 4;
        const void *s = back + (size_t)j * gfx_w + x0;
        size_t n = (x1 - x0) / 2;
        asm volatile("rep movsq" : "+D"(d), "+S"(s), "+c"(n) : : "memory");
        if ((x1 - x0) & 1) *(uint32_t *)d = *(const uint32_t *)s;
    }
}
static void draw_cursor(int x, int y, int sc, int rx0, int ry0, int rx1, int ry1) {
    uint32_t pw = pack(0xFFFFFF), pb = pack(0x000000);
    for (int r = 0; r < 19; r++) for (int c = 0; c < 12; c++) {
        char ch = cur_spr[r][c]; if (ch == ' ') continue;
        uint32_t p = ch == 'X' ? pb : pw;
        for (int j = 0; j < sc; j++) for (int i = 0; i < sc; i++) {
            int px = x + c * sc + i, py = y + r * sc + j;
            if (px < rx0 || px >= rx1 || py < ry0 || py >= ry1) continue;
            *(uint32_t *)(fbmem + (size_t)py * fbpitch + (size_t)px * 4) = p;
        }
    }
}
void gfx_present(void) {
    int ux0 = dx0, uy0 = dy0, ux1 = dx1, uy1 = dy1; int have = dx1 > dx0;
    int cw = 12 * cur_sc, ch = 19 * cur_sc;
    if (cur_moved) {
        int ow = 12 * cur_osc, oh = 19 * cur_osc;
        int a[2][4] = {{cur_ox, cur_oy, cur_ox + ow, cur_oy + oh}, {cur_x, cur_y, cur_x + cw, cur_y + ch}};
        for (int k = 0; k < 2; k++) {
            if (!have) { ux0 = a[k][0]; uy0 = a[k][1]; ux1 = a[k][2]; uy1 = a[k][3]; have = 1; continue; }
            if (a[k][0] < ux0) ux0 = a[k][0]; if (a[k][1] < uy0) uy0 = a[k][1];
            if (a[k][2] > ux1) ux1 = a[k][2]; if (a[k][3] > uy1) uy1 = a[k][3];
        }
    }
    dx0 = dy0 = dx1 = dy1 = 0; cur_moved = 0;
    if (!have) return;
    if (ux0 < 0) ux0 = 0; if (uy0 < 0) uy0 = 0; if (ux1 > gfx_w) ux1 = gfx_w; if (uy1 > gfx_h) uy1 = gfx_h;
    if (ux0 >= ux1 || uy0 >= uy1) return;
    copy_rect(ux0, uy0, ux1, uy1);
    if (cur_x < ux1 && cur_x + cw > ux0 && cur_y < uy1 && cur_y + ch > uy0) draw_cursor(cur_x, cur_y, cur_sc, ux0, uy0, ux1, uy1);
    if (blt_only) plat_gop_blt(fbmem, ux0, uy0, ux1 - ux0, uy1 - uy0, fbpitch);
}
