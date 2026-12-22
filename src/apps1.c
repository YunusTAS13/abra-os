// Not Defteri, Hesap Makinesi, Boya
#include "kdefs.h"

FsFile g_files[FS_MAX];
FsFile *fs_find(const char *n) { for (int i = 0; i < FS_MAX; i++) if (g_files[i].used && !strcmp(g_files[i].name, n)) return &g_files[i]; return 0; }
FsFile *fs_create(const char *n) {
    FsFile *f = fs_find(n); if (f) return f;
    for (int i = 0; i < FS_MAX; i++) if (!g_files[i].used) { memset(&g_files[i], 0, sizeof(FsFile)); strncpy_s(g_files[i].name, n, 32); g_files[i].used = true; return &g_files[i]; }
    return 0;
}
int fs_write(const char *n, const void *d, uint32_t len) {
    FsFile *f = fs_create(n); if (!f) return -1;
    if (len + 1 > f->cap) { uint8_t *nb = kmalloc(len + 1); if (!nb) return -1; kfree(f->data); f->data = nb; f->cap = len + 1; }
    memcpy(f->data, d, len); f->data[len] = 0; f->size = len; return 0;
}
int fs_delete(const char *n) { FsFile *f = fs_find(n); if (!f) return -1; kfree(f->data); memset(f, 0, sizeof *f); return 0; }
void fs_init(void) {
    const char *r = "ABRA OS'a hoş geldiniz!\n\nBu dosya RAM diskte durur; kapatınca silinir.\nNot Defteri'nde Ctrl+S ile kaydedebilirsiniz.\nTerminal için 'yardim' yazın.\n";
    fs_write("OKU.TXT", r, strlen(r));
    const char *h = "HELLO WORLD!\n"; fs_write("HELLO.TXT", h, strlen(h));
}

// ---------------- NOT DEFTERI ----------------
char g_clip[2048];
typedef struct { uint16_t *b; int len, cap, cur, top, left, sel; char file[32]; int modified; int mode; char inp[32]; int inplen; } Note;
static void note_ins(Note *n, uint16_t c) {
    if (n->len + 2 > n->cap) { int nc = n->cap * 2; uint16_t *nb = kmalloc(nc * 2); if (!nb) return; memcpy(nb, n->b, n->len * 2); kfree(n->b); n->b = nb; n->cap = nc; }
    memmove(n->b + n->cur + 1, n->b + n->cur, (n->len - n->cur) * 2); n->b[n->cur++] = c; n->len++; n->modified = 1;
}
static void note_load(Note *n, const char *name) {
    FsFile *f = fs_find(name); n->len = n->cur = n->top = n->left = 0; n->modified = 0;
    strncpy_s(n->file, name, 32);
    if (!f) return;
    const char *p = (const char *)f->data, *e = p + f->size;
    while (p < e) { int c = utf8_decode(&p); if (!c) break; if (c == '\r') continue; n->cur = n->len; note_ins(n, c); }
    n->cur = 0; n->modified = 0;
}
static int note_save(Note *n) {
    char *o = kmalloc(n->len * 3 + 1); if (!o) return -1; int l = 0;
    for (int i = 0; i < n->len; i++) l += utf8_encode(n->b[i], o + l);
    int r = fs_write(n->file, o, l); kfree(o); if (!r) n->modified = 0; return r;
}
static void note_init(Window *w, const char *arg) {
    Note *n = kcalloc(sizeof *n); n->sel = -1; n->cap = 1024; n->b = kmalloc(n->cap * 2); w->st = n;
    if (arg && *arg) { note_load(n, arg); char t[48]; ksnprintf(t, sizeof t, "NOTEPAD - %s", arg); gui_set_title(w, t); }
}
static void note_close(Window *w) { Note *n = w->st; kfree(n->b); kfree(n); }
static void note_linecol(Note *n, int pos, int *line, int *col) {
    int l = 0, c = 0; for (int i = 0; i < pos; i++) { if (n->b[i] == '\n') { l++; c = 0; } else c++; } *line = l; *col = c;
}
static int note_linestart(Note *n, int line) { int l = 0, i = 0; while (i < n->len && l < line) { if (n->b[i++] == '\n') l++; } return i; }
static int note_linelen(Note *n, int st) { int i = st; while (i < n->len && n->b[i] != '\n') i++; return i - st; }
static void note_range(Note *n, int *a, int *b) { if (n->sel < 0) { *a = *b = n->cur; return; } *a = n->sel < n->cur ? n->sel : n->cur; *b = n->sel < n->cur ? n->cur : n->sel; }
static int note_delsel(Note *n) {
    int a, b; note_range(n, &a, &b); n->sel = -1; if (a == b) return 0;
    memmove(n->b + a, n->b + b, (n->len - b) * 2); n->len -= b - a; n->cur = a; n->modified = 1; return 1;
}
static void note_copy(Note *n) {
    int a, b; note_range(n, &a, &b); int l = 0;
    for (int i = a; i < b && l < 2040; i++) l += utf8_encode(n->b[i], g_clip + l);
    g_clip[l] = 0;
}
static void note_draw(Window *w, int x, int y, int cw, int ch) {
    Note *n = w->st; int s = g_scale, fw = CW(s), fh = CH(s), sb = fh + S(4);
    int rows = (ch - sb) / fh, cols = (cw - S(8)) / fw;
    int line, col; note_linecol(n, n->cur, &line, &col);
    if (line < n->top) n->top = line; if (line >= n->top + rows) n->top = line - rows + 1;
    if (col < n->left) n->left = col; if (col >= n->left + cols) n->left = col - cols + 1;
    int p = note_linestart(n, n->top);
    for (int r = 0; r < rows; r++) {
        int ll = note_linelen(n, p);
        int sa, sb2; note_range(n, &sa, &sb2);
        for (int c = 0; c < cols; c++) { int ci = n->left + c; if (ci >= ll) break;
            if (p + ci >= sa && p + ci < sb2) gfx_fill(x + S(4) + c * fw, y + r * fh, fw, fh, RGB(0x9C, 0xB4, 0xF0));
            gfx_glyph(x + S(4) + c * fw, y + r * fh, n->b[p + ci], C_TEXT, s); }
        if (n->top + r == line && n->mode == 0) gfx_fill(x + S(4) + (col - n->left) * fw, y + r * fh + fh - S(3), fw, S(2), RGB(0xC0, 0x20, 0x20));
        p += ll + 1; if (p > n->len + 1) break;
    }
    gfx_fill(x, y + ch - sb, cw, sb, RGB(0xB8, 0xC4, 0xE8));
    char st[160];
    if (n->mode) { n->inp[n->inplen] = 0; ksnprintf(st, sizeof st, "%s: %s_", n->mode == 1 ? "Kaydet (dosya adı)" : "Aç (dosya adı)", n->inp); }
    else ksnprintf(st, sizeof st, "Satır %d  Sütun %d   %s%s   [Ctrl+S kaydet, Ctrl+O aç, Ctrl+N yeni]", line + 1, col + 1, n->file[0] ? n->file : "(adsız)", n->modified ? " *" : "");
    gfx_text(x + S(4), y + ch - sb + S(2), st, C_TEXT, s);
}
static void note_key(Window *w, const KeyEvent *k) {
    Note *n = w->st; uint32_t c = k->key;
    if (n->mode) {
        if (c == K_ESC) n->mode = 0;
        else if (c == K_ENTER) {
            n->inp[n->inplen] = 0;
            if (n->inplen) {
                if (n->mode == 1) { strncpy_s(n->file, n->inp, 32); note_save(n); }
                else note_load(n, n->inp);
                char t[48]; ksnprintf(t, sizeof t, "NOTEPAD - %s", n->file); gui_set_title(w, t);
            }
            n->mode = 0;
        } else if (c == K_BKSP) { if (n->inplen) n->inplen--; }
        else if (c >= 32 && c < 127 && n->inplen < 30) n->inp[n->inplen++] = to_upper_ascii(c);
        gui_inv_win(w); return;
    }
    if (k->mods & MOD_CTRL) {
        if (c == 'a') { n->sel = 0; n->cur = n->len; }
        else if (c == 'c') note_copy(n);
        else if (c == 'x') { note_copy(n); note_delsel(n); }
        else if (c == 'v') { note_delsel(n); const char *p = g_clip; int ch2; while ((ch2 = utf8_decode(&p))) note_ins(n, ch2); }
        else if (c == 's') { if (n->file[0]) { note_save(n); } else { n->mode = 1; n->inplen = 0; } }
        else if (c == 'o') { n->mode = 2; n->inplen = 0; }
        else if (c == 'n') { n->len = n->cur = 0; n->file[0] = 0; n->modified = 0; gui_set_title(w, "NOTEPAD"); }
        gui_inv_win(w); return;
    }
    int line, col; note_linecol(n, n->cur, &line, &col);
    int movekey = c == K_LEFT || c == K_RIGHT || c == K_UP || c == K_DOWN || c == K_HOME || c == K_END || c == K_PGUP || c == K_PGDN;
    if (movekey) { if ((k->mods & MOD_SHIFT) && n->sel < 0) n->sel = n->cur; else if (!(k->mods & MOD_SHIFT)) n->sel = -1; }
    else if ((c == K_BKSP || c == K_DEL) && note_delsel(n)) { gui_inv_win(w); return; }
    else if ((c == K_ENTER || c == K_TAB || (c >= 32 && c < 0x250))) note_delsel(n);
    note_linecol(n, n->cur, &line, &col);
    switch (c) {
    case K_LEFT: if (n->cur) n->cur--; break;
    case K_RIGHT: if (n->cur < n->len) n->cur++; break;
    case K_UP: if (line) { int st = note_linestart(n, line - 1); int ll = note_linelen(n, st); n->cur = st + (col < ll ? col : ll); } break;
    case K_DOWN: { int ls = note_linestart(n, line), ll = note_linelen(n, ls);
        if (ls + ll < n->len) { int nl = ls + ll + 1, l2 = note_linelen(n, nl); n->cur = nl + (col < l2 ? col : l2); } break; }
    case K_HOME: n->cur = note_linestart(n, line); break;
    case K_END: { int st = note_linestart(n, line); n->cur = st + note_linelen(n, st); break; }
    case K_PGUP: { int tl = line > 10 ? line - 10 : 0, st = note_linestart(n, tl), ll = note_linelen(n, st); n->cur = st + (col < ll ? col : ll); break; }
    case K_PGDN: { int tl = line + 10, st = note_linestart(n, tl); if (st > n->len) st = n->len; int ll = note_linelen(n, st); n->cur = st + (col < ll ? col : ll); break; }
    case K_BKSP: if (n->cur) { memmove(n->b + n->cur - 1, n->b + n->cur, (n->len - n->cur) * 2); n->cur--; n->len--; n->modified = 1; } break;
    case K_DEL: if (n->cur < n->len) { memmove(n->b + n->cur, n->b + n->cur + 1, (n->len - n->cur - 1) * 2); n->len--; n->modified = 1; } break;
    case K_ENTER: note_ins(n, '\n'); break;
    case K_TAB: for (int i = 0; i < 4; i++) note_ins(n, ' '); break;
    default: if (c >= 32 && c < 0x250) note_ins(n, c);
    }
    gui_inv_win(w);
}
static void note_mouse(Window *w, int mx, int my, int btn, int ev, int wheel) {
    Note *n = w->st;
    if (ev == EV_WHEEL) { n->top += wheel * 3; if (n->top < 0) n->top = 0; gui_inv_win(w); return; }
    if (ev != EV_DOWN) return;
    int fw = CW(g_scale), fh = CH(g_scale);
    n->sel = -1; int line = n->top + my / fh, col = n->left + (mx - S(4)) / fw; if (col < 0) col = 0;
    int st = note_linestart(n, line); if (st > n->len) st = note_linestart(n, 0x7fffffff);
    int ll = note_linelen(n, st); n->cur = st + (col < ll ? col : ll); gui_inv_win(w);
}

// ---------------- HESAP MAKINESI ----------------
typedef struct { double acc, val; char op; int fresh, err; char disp[32]; int dig; int dot; } Calc;
void fmt_double(double v, char *o, int n) {
    if (v != v || v > 1e300 || v < -1e300) { strncpy_s(o, "Hata", n); return; }
    int neg = v < 0; if (neg) v = -v;
    if (v >= 1e15) { strncpy_s(o, "Taşma", n); return; }
    unsigned long long ip = (unsigned long long)v; double fr = v - (double)ip;
    unsigned long long f = (unsigned long long)(fr * 1e8 + 0.5); if (f >= 100000000ull) { ip++; f -= 100000000ull; }
    char t[40]; if (neg && (ip || f)) ksnprintf(t, sizeof t, "-%llu", ip); else ksnprintf(t, sizeof t, "%llu", ip);
    if (f) { char fs[12]; ksnprintf(fs, sizeof fs, "%08llu", f); int l = 8; while (l && fs[l - 1] == '0') l--; fs[l] = 0; int tl = strlen(t); t[tl] = '.'; strncpy_s(t + tl + 1, fs, 12); }
    strncpy_s(o, t, n);
}
static double parse_disp(const char *s) {
    double v = 0, d = 0.1; int neg = 0, dot = 0;
    if (*s == '-') { neg = 1; s++; }
    for (; *s; s++) { if (*s == '.') dot = 1; else if (*s >= '0' && *s <= '9') { if (!dot) v = v * 10 + (*s - '0'); else { v += (*s - '0') * d; d /= 10; } } }
    return neg ? -v : v;
}
static double calc_apply(double a, char op, double b, int *err) {
    switch (op) { case '+': return a + b; case '-': return a - b; case '*': return a * b; case '/': if (b == 0) { *err = 1; return 0; } return a / b; }
    return b;
}
static void calc_init(Window *w, const char *a) { Calc *c = kcalloc(sizeof *c); strncpy_s(c->disp, "0", 32); c->fresh = 1; w->st = c; }
static void calc_close(Window *w) { kfree(w->st); }
static void calc_press(Calc *c, int ch) {
    if (c->err && ch != 'C') return;
    if ((ch >= '0' && ch <= '9')) {
        if (c->fresh) { c->disp[0] = 0; c->fresh = 0; }
        int l = strlen(c->disp); if (l >= 15) return;
        if (!strcmp(c->disp, "0")) l = 0;
        c->disp[l] = ch; c->disp[l + 1] = 0;
    } else if (ch == '.') {
        if (c->fresh) { strncpy_s(c->disp, "0", 32); c->fresh = 0; }
        for (char *p = c->disp; *p; p++) if (*p == '.') return;
        int l = strlen(c->disp); c->disp[l] = '.'; c->disp[l + 1] = 0;
    } else if (ch == 'C') { c->acc = 0; c->op = 0; c->err = 0; c->fresh = 1; strncpy_s(c->disp, "0", 32); }
    else if (ch == 8) { int l = strlen(c->disp); if (!c->fresh && l > 1) c->disp[l - 1] = 0; else if (!c->fresh) strncpy_s(c->disp, "0", 32); if (!strcmp(c->disp, "-")) strncpy_s(c->disp, "0", 32); }
    else if (ch == 'n') { double v = -parse_disp(c->disp); fmt_double(v, c->disp, 32); }
    else if (ch == '%') { double v = parse_disp(c->disp) / 100.0; fmt_double(v, c->disp, 32); c->fresh = 1; }
    else if (ch == '+' || ch == '-' || ch == '*' || ch == '/' || ch == '=') {
        double v = parse_disp(c->disp);
        if (c->op && !c->fresh) { c->acc = calc_apply(c->acc, c->op, v, &c->err); }
        else if (!c->op) c->acc = v;
        if (c->err) { strncpy_s(c->disp, "Hata", 32); return; }
        fmt_double(c->acc, c->disp, 32);
        c->op = ch == '=' ? 0 : ch; c->fresh = 1;
    }
}
static const char calc_keys[5][4] = {{'C', 8, '%', '/'}, {'7', '8', '9', '*'}, {'4', '5', '6', '-'}, {'1', '2', '3', '+'}, {'n', '0', '.', '='}};
static const char *calc_lbl[5][4] = {{"C", "<-", "%", "/"}, {"7", "8", "9", "x"}, {"4", "5", "6", "-"}, {"1", "2", "3", "+"}, {"+/-", "0", ".", "="}};
static void calc_draw(Window *w, int x, int y, int cw, int ch) {
    Calc *c = w->st; int s = g_scale, dh = S(56);
    gfx_fill(x + S(6), y + S(6), cw - S(12), dh - S(6), RGB(0x20, 0x2C, 0x20)); gfx_frame(x + S(6), y + S(6), cw - S(12), dh - S(6), C_WIN_FRM, S(2));
    int tw = gfx_text_w(c->disp, s * 2); gfx_text(x + cw - S(14) - tw, y + S(12), c->disp, RGB(0x90, 0xFF, 0x90), s * 2);
    int bw = (cw - S(12)) / 4, bh = (ch - dh - S(10)) / 5;
    for (int r = 0; r < 5; r++) for (int q = 0; q < 4; q++) {
        int bx = x + S(6) + q * bw, by = y + dh + S(4) + r * bh;
        int op = q == 3 || (r == 0 && q < 3);
        gfx_fill(bx + S(2), by + S(2), bw - S(4), bh - S(4), op ? RGB(0x8A, 0xA0, 0xE0) : RGB(0xF4, 0xF6, 0xFA)); gfx_frame(bx + S(2), by + S(2), bw - S(4), bh - S(4), C_WIN_FRM, 1);
        gfx_text(bx + (bw - gfx_text_w(calc_lbl[r][q], s)) / 2, by + (bh - CH(s)) / 2, calc_lbl[r][q], C_TEXT, s);
    }
}
static void calc_key(Window *w, const KeyEvent *k) {
    Calc *c = w->st; uint32_t ch = k->key;
    if (ch == K_ENTER) ch = '='; else if (ch == K_ESC || ch == K_DEL) ch = 'C'; else if (ch == K_BKSP) ch = 8;
    if ((ch >= '0' && ch <= '9') || ch == '.' || ch == ',' || ch == '+' || ch == '-' || ch == '*' || ch == '/' || ch == '=' || ch == 'C' || ch == 8 || ch == '%') calc_press(c, ch == ',' ? '.' : ch);
    else if (ch == 'x') calc_press(c, '*');
    gui_inv_win(w);
}
static void calc_mouse(Window *w, int mx, int my, int btn, int ev, int wh) {
    if (ev != EV_DOWN) return; Calc *c = w->st; int x, y, cw, ch; client_rect(w, &x, &y, &cw, &ch);
    int dh = S(56), bw = (cw - S(12)) / 4, bh = (ch - dh - S(10)) / 5;
    int q = (mx - S(6)) / bw, r = (my - dh - S(4)) / bh;
    if (mx >= S(6) && my >= dh + S(4) && q >= 0 && q < 4 && r >= 0 && r < 5) { calc_press(c, calc_keys[r][q]); gui_inv_win(w); }
}

// ---------------- BOYA ----------------
#define PW 1400
#define PH 900
typedef struct { uint32_t *cv; int tool, size, col, drawing, lx, ly, sx, sy; uint32_t *snap; } Paint;
static const uint32_t pal[16] = {0x000000, 0xFFFFFF, 0x808080, 0xC0C0C0, 0xC02020, 0xFF4040, 0xE08020, 0xF0D020, 0x20A040, 0x60E060, 0x2040C0, 0x40A0F0, 0x8030C0, 0xE060E0, 0x804020, 0x40E0D0};
static void paint_init(Window *w, const char *a) {
    Paint *p = kcalloc(sizeof *p); p->cv = kmalloc(PW * PH * 4); p->snap = kmalloc(PW * PH * 4); p->size = 3; p->col = 0;
    for (int i = 0; i < PW * PH; i++) p->cv[i] = 0xFFFFFF; w->st = p;
}
static void paint_close(Window *w) { Paint *p = w->st; kfree(p->cv); kfree(p->snap); kfree(p); }
static void cv_disc(Paint *p, int x, int y, int r, uint32_t c) {
    for (int j = -r; j <= r; j++) for (int i = -r; i <= r; i++) {
        if (i * i + j * j > r * r + r) continue; int px = x + i, py = y + j;
        if (px >= 0 && py >= 0 && px < PW && py < PH) p->cv[py * PW + px] = c;
    }
}
static void cv_line(Paint *p, int x0, int y0, int x1, int y1, int r, uint32_t c) {
    int dx = x1 > x0 ? x1 - x0 : x0 - x1, dy = y1 > y0 ? y0 - y1 : y1 - y0, sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1, e = dx + dy;
    for (int n = 0; n < 4000; n++) { cv_disc(p, x0, y0, r, c); if (x0 == x1 && y0 == y1) break; int e2 = 2 * e; if (e2 >= dy) { e += dy; x0 += sx; } if (e2 <= dx) { e += dx; y0 += sy; } }
}
static void cv_fill(Paint *p, int x, int y, uint32_t nc) {
    if (x < 0 || y < 0 || x >= PW || y >= PH) return; uint32_t oc = p->cv[y * PW + x]; if (oc == nc) return;
    int cap = 200000, sp = 0; int *st = kmalloc(cap * 4); if (!st) return; st[sp++] = y * PW + x;
    while (sp) {
        int v = st[--sp]; int px = v % PW, py = v / PW;
        if (p->cv[v] != oc) continue;
        int l = px, r = px; while (l > 0 && p->cv[py * PW + l - 1] == oc) l--; while (r < PW - 1 && p->cv[py * PW + r + 1] == oc) r++;
        for (int i = l; i <= r; i++) { p->cv[py * PW + i] = nc;
            if (py > 0 && p->cv[(py - 1) * PW + i] == oc && sp < cap - 1) st[sp++] = (py - 1) * PW + i;
            if (py < PH - 1 && p->cv[(py + 1) * PW + i] == oc && sp < cap - 1) st[sp++] = (py + 1) * PW + i; }
    }
    kfree(st);
}
static const char *tool_lbl[6] = {"KALEM", "SILGI", "CIZGI", "KUTU", "DOLGU", "TEMIZLE"};
static const int sizes[4] = {1, 3, 6, 12};
static int pal_w(void) { return S(86); }
static void paint_draw(Window *w, int x, int y, int cw, int ch) {
    Paint *p = w->st; int pw = pal_w();
    gfx_fill(x, y, pw, ch, RGB(0xB8, 0xC4, 0xE8));
    for (int i = 0; i < 6; i++) { int by = y + S(4) + i * S(26); gfx_fill(x + S(4), by, pw - S(8), S(22), p->tool == i ? RGB(0x8A, 0xA0, 0xE0) : RGB(0xF4, 0xF6, 0xFA)); gfx_frame(x + S(4), by, pw - S(8), S(22), C_WIN_FRM, 1);
        int sc = g_scale; char t[8]; strncpy_s(t, tool_lbl[i], 8); gfx_text(x + S(8), by + (S(22) - CH(sc) * 2 / 3) / 2 - S(2), t, C_TEXT, sc > 1 ? sc - 1 + 0 : 1); }
    for (int i = 0; i < 4; i++) { int bx = x + S(4) + i * S(19), by = y + S(166); gfx_fill(bx, by, S(17), S(22), p->size == sizes[i] ? RGB(0x8A, 0xA0, 0xE0) : RGB(0xF4, 0xF6, 0xFA)); gfx_frame(bx, by, S(17), S(22), C_WIN_FRM, 1);
        int d = sizes[i] > 6 ? S(10) : sizes[i] > 2 ? S(6) : S(2); gfx_fill(bx + (S(17) - d) / 2, by + (S(22) - d) / 2, d, d, C_TEXT); }
    for (int i = 0; i < 16; i++) { int bx = x + S(4) + (i % 2) * S(39), by = y + S(196) + (i / 2) * S(26); gfx_fill(bx, by, S(35), S(22), pal[i]); gfx_frame(bx, by, S(35), S(22), p->col == i ? RGB(255, 0, 0) : C_WIN_FRM, p->col == i ? S(3) : 1); }
    gfx_blit(x + pw, y, p->cv, PW, PH, 0, 0, cw - pw, ch);
}
static void paint_mouse(Window *w, int mx, int my, int btn, int ev, int wh) {
    Paint *p = w->st; int pw = pal_w(); int cx = mx - pw, cy = my;
    if (ev == EV_DOWN) {
        if (mx < pw) {
            for (int i = 0; i < 6; i++) if (my >= S(4) + i * S(26) && my < S(26) + i * S(26) && mx >= S(4)) { if (i == 5) { for (int k = 0; k < PW * PH; k++) p->cv[k] = 0xFFFFFF; } else p->tool = i; }
            for (int i = 0; i < 4; i++) if (mx >= S(4) + i * S(19) && mx < S(21) + i * S(19) && my >= S(166) && my < S(188)) p->size = sizes[i];
            for (int i = 0; i < 16; i++) { int bx = S(4) + (i % 2) * S(39), by = S(196) + (i / 2) * S(26); if (mx >= bx && mx < bx + S(35) && my >= by && my < by + S(22)) p->col = i; }
            gui_inv_win(w); return;
        }
        p->drawing = 1; p->lx = p->sx = cx; p->ly = p->sy = cy; memcpy(p->snap, p->cv, PW * PH * 4);
        uint32_t c = p->tool == 1 ? 0xFFFFFF : pal[p->col];
        if (p->tool == 0 || p->tool == 1) cv_disc(p, cx, cy, p->tool == 1 ? p->size * 2 + 1 : p->size, c);
        else if (p->tool == 4) { cv_fill(p, cx, cy, pal[p->col]); p->drawing = 0; }
    } else if (ev == EV_MOVE && p->drawing) {
        uint32_t c = p->tool == 1 ? 0xFFFFFF : pal[p->col];
        if (p->tool <= 1) { cv_line(p, p->lx, p->ly, cx, cy, p->tool == 1 ? p->size * 2 + 1 : p->size, c); }
        else {
            memcpy(p->cv, p->snap, PW * PH * 4);
            if (p->tool == 2) cv_line(p, p->sx, p->sy, cx, cy, p->size, c);
            else if (p->tool == 3) { cv_line(p, p->sx, p->sy, cx, p->sy, p->size, c); cv_line(p, cx, p->sy, cx, cy, p->size, c); cv_line(p, cx, cy, p->sx, cy, p->size, c); cv_line(p, p->sx, cy, p->sx, p->sy, p->size, c); }
        }
        p->lx = cx; p->ly = cy;
    } else if (ev == EV_UP) p->drawing = 0;
    gui_inv_win(w);
}
static void paint_key(Window *w, const KeyEvent *k) { Paint *p = w->st; if (k->key >= '1' && k->key <= '6') { p->tool = k->key - '1'; if (p->tool == 5) { p->tool = 0; for (int i = 0; i < PW * PH; i++) p->cv[i] = 0xFFFFFF; } gui_inv_win(w); } }

const AppDef app_notepad = {"Not Defteri", "NOT", RGB(0xB0, 0xB0, 0xB0), 620, 420, note_init, note_draw, note_key, note_mouse, 0, note_close};
const AppDef app_calc = {"Hesap Makinesi", "CLC", RGB(0xB8, 0xA8, 0x78), 300, 400, calc_init, calc_draw, calc_key, calc_mouse, 0, calc_close};
const AppDef app_paint = {"Boya", "PNT", RGB(0xD0, 0x30, 0x40), 760, 520, paint_init, paint_draw, paint_key, paint_mouse, 0, paint_close};
