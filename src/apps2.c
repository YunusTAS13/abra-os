// Terminal, Dosyalar, Yilan, Ayarlar, Sistem
#include "kdefs.h"
void fmt_double(double v, char *o, int n);

// ---------------- TERMINAL ----------------
#define TL 300
#define TC 240
typedef struct { char (*ln)[TC]; int nl; char inp[200]; int il; int sb; char hist[16][200]; int nh, hp; } Term;
static void t_putline(Term *t, const char *s) {
    if (t->nl == TL) { memmove(t->ln[0], t->ln[1], (TL - 1) * TC); t->nl--; }
    strncpy_s(t->ln[t->nl++], s, TC);
}
static void t_print(Term *t, const char *s) {
    char b[TC]; int l = 0;
    for (; *s; s++) {
        if (*s == '\n' || l >= TC - 4) { b[l] = 0; t_putline(t, b); l = 0; if (*s == '\n') continue; }
        b[l++] = *s;
    }
    if (l) { b[l] = 0; t_putline(t, b); }
}
static void t_printf(Term *t, const char *f, ...);
static double ev_expr(const char **p, int *err);
static void skipws(const char **p) { while (**p == ' ') (*p)++; }
static double ev_atom(const char **p, int *err) {
    skipws(p); double v = 0;
    if (**p == '(') { (*p)++; v = ev_expr(p, err); skipws(p); if (**p == ')') (*p)++; else *err = 1; return v; }
    if (**p == '-') { (*p)++; return -ev_atom(p, err); }
    if (!((**p >= '0' && **p <= '9') || **p == '.')) { *err = 1; return 0; }
    double d = 0.1; int dot = 0;
    for (; (**p >= '0' && **p <= '9') || **p == '.'; (*p)++) { if (**p == '.') dot = 1; else if (!dot) v = v * 10 + (**p - '0'); else { v += (**p - '0') * d; d /= 10; } }
    return v;
}
static double ev_term(const char **p, int *err) {
    double v = ev_atom(p, err);
    for (;;) { skipws(p); char o = **p; if (o != '*' && o != '/' && o != 'x') return v; (*p)++; double r = ev_atom(p, err);
        if (o == '/') { if (r == 0) { *err = 1; return 0; } v /= r; } else v *= r; }
}
static double ev_expr(const char **p, int *err) {
    double v = ev_term(p, err);
    for (;;) { skipws(p); char o = **p; if (o != '+' && o != '-') return v; (*p)++; double r = ev_term(p, err); v = o == '+' ? v + r : v - r; }
}
static void term_cmd(Window *w, Term *t, char *cmd) {
    char *a[8]; int n = 0; char *p = cmd;
    while (*p && n < 8) { while (*p == ' ') *p++ = 0; if (!*p) break; a[n++] = p; while (*p && *p != ' ') p++; }
    if (!n) return;
    for (char *q = a[0]; *q; q++) *q = to_upper_ascii(*q) + (to_upper_ascii(*q) >= 'A' && to_upper_ascii(*q) <= 'Z' ? 32 : 0);
    char *c = a[0]; const char *rest = n > 1 ? a[1] : "";
    if (!strcmp(c, "yardim") || !strcmp(c, "help") || !strcmp(c, "?")) {
        t_print(t, "Komutlar:\n  yardim            bu yardım\n  temizle           ekranı temizle\n  yaz <metin>       metni yazdır\n  surum             sürüm bilgisi\n  bilgi             sistem özeti\n"
                   "  bellek            bellek durumu\n  saat              tarih ve saat\n  ls                dosyaları listele\n  oku <dosya>       dosyayı göster\n  kaydet <d> <m>    dosyaya yaz\n"
                   "  sil <dosya>       dosyayı sil\n  kopyala <a> <b>   dosya kopyala\n  ac <uygulama|dosya>  uygulama/dosya aç\n  hesapla <ifade>   örn: hesapla (2+3)*4\n"
                   "  ip                ağ bağlantısı bilgisi\n  ping <ip|ad> [n]  örn: ping 10.0.2.2 veya ping google.com\n  usb               USB denetleyici ve cihaz bilgisi\n"
                   "  klavye tr / us    klavye düzeni\n  yenidenbaslat     yeniden başlat\n  kapat             bilgisayarı kapat\n  Uygulamalar: notepad calc paint term dosyalar yilan ayarlar sistem mayin");
    } else if (!strcmp(c, "usb")) {
        char ub[160]; usb_info(ub, sizeof ub); t_print(t, ub);
    } else if (!strcmp(c, "ip") || !strcmp(c, "ag") || !strcmp(c, "ifconfig")) {
        char b[512]; net_cfg(b, sizeof b); t_print(t, b);
    } else if (!strcmp(c, "ping")) {
        if (n < 2) { t_print(t, "kullanım: ping <ip veya ad> [paket sayısı]"); return; }
        int cnt = 4; if (n > 2) { cnt = 0; for (const char *p = a[2]; *p >= '0' && *p <= '9'; p++) cnt = cnt * 10 + (*p - '0'); if (cnt < 1) cnt = 4; }
        int r = net_ping_start(a[1], cnt);
        if (r == -1) t_print(t, "Ağ bağdaştırıcısı bulunamadı (e1000 yok).");
        else if (r == -2) t_print(t, "Ad çözümlenemedi (DNS).");
        else if (r < 0) t_print(t, "Ping başlatılamadı.");
    } else if (!strcmp(c, "temizle") || !strcmp(c, "clear") || !strcmp(c, "cls")) t->nl = 0;
    else if (!strcmp(c, "yaz") || !strcmp(c, "echo")) { char b[200] = ""; for (int i = 1; i < n; i++) { strncpy_s(b + strlen(b), a[i], 200 - strlen(b)); if (i + 1 < n) strncpy_s(b + strlen(b), " ", 200 - strlen(b)); } t_print(t, b); }
    else if (!strcmp(c, "surum") || !strcmp(c, "ver")) t_print(t, "ABRA OS " ABRA_VERSION " (x86-64, BIOS+UEFI)");
    else if (!strcmp(c, "bilgi") || !strcmp(c, "info")) {
        char cpu[64]; cpu_brand(cpu); t_printf(t, "ABRA OS %s", ABRA_VERSION); t_printf(t, "Önyükleme : %s", plat_name()); t_printf(t, "İşlemci   : %s", cpu);
        t_printf(t, "Ekran     : %dx%d", gfx_w, gfx_h); t_printf(t, "Bellek    : %d MB boş / %d MB", (int)(heap_free_bytes() >> 20), (int)(heap_total_bytes() >> 20));
        t_printf(t, "Klavye    : %s", g_layout ? "US" : "TR-Q");
        { char ub[160]; usb_info(ub, sizeof ub); t_print(t, ub); }
        { char nb[256]; net_cfg(nb, sizeof nb); char *nl = nb; int c = 0; while (*nl) { char ln[80]; int k = 0; while (*nl && *nl != '\n') { if (k < 79) ln[k++] = *nl; nl++; } if (*nl == '\n') nl++; ln[k] = 0;
            if (!strncmp(ln, "IP     :", 8) || !strncmp(ln, "Ağ     :", 7)) t_print(t, ln); if (++c > 8) break; } }
    }
    else if (!strcmp(c, "bellek") || !strcmp(c, "mem")) t_printf(t, "Yığın: %d KB boş / %d KB toplam", (int)(heap_free_bytes() >> 10), (int)(heap_total_bytes() >> 10));
    else if (!strcmp(c, "saat") || !strcmp(c, "date") || !strcmp(c, "time")) { TimeInfo ti; plat_get_time(&ti); t_printf(t, "%02d.%02d.%04d %02d:%02d:%02d", ti.day, ti.mon, ti.year, ti.hour, ti.min, ti.sec); }
    else if (!strcmp(c, "ls") || !strcmp(c, "dir") || !strcmp(c, "liste")) { int k = 0; for (int i = 0; i < FS_MAX; i++) if (g_files[i].used) { t_printf(t, "  %-20s %6u bayt", g_files[i].name, g_files[i].size); k++; } if (!k) t_print(t, "(boş)"); }
    else if (!strcmp(c, "oku") || !strcmp(c, "cat")) {
        char nm[32]; strncpy_s(nm, rest, 32); for (char *q = nm; *q; q++) *q = to_upper_ascii(*q);
        FsFile *f = fs_find(nm); if (!f) t_print(t, "Dosya yok."); else t_print(t, (const char *)f->data);
    }
    else if (!strcmp(c, "kaydet")) {
        if (n < 2) { t_print(t, "kullanım: kaydet DOSYA metin"); return; }
        char nm[32]; strncpy_s(nm, a[1], 32); for (char *q = nm; *q; q++) *q = to_upper_ascii(*q);
        char b[200] = ""; for (int i = 2; i < n; i++) { strncpy_s(b + strlen(b), a[i], 200 - strlen(b)); if (i + 1 < n) strncpy_s(b + strlen(b), " ", 200 - strlen(b)); }
        strncpy_s(b + strlen(b), "\n", 200 - strlen(b)); fs_write(nm, b, strlen(b)); t_print(t, "Kaydedildi.");
    }
    else if (!strcmp(c, "sil") || !strcmp(c, "rm")) { char nm[32]; strncpy_s(nm, rest, 32); for (char *q = nm; *q; q++) *q = to_upper_ascii(*q); t_print(t, fs_delete(nm) ? "Dosya yok." : "Silindi."); }
    else if (!strcmp(c, "kopyala") || !strcmp(c, "cp")) {
        if (n < 3) { t_print(t, "kullanım: kopyala KAYNAK HEDEF"); return; }
        char s1[32], d1[32]; strncpy_s(s1, a[1], 32); strncpy_s(d1, a[2], 32);
        for (char *q = s1; *q; q++) *q = to_upper_ascii(*q); for (char *q = d1; *q; q++) *q = to_upper_ascii(*q);
        FsFile *f = fs_find(s1); if (!f) t_print(t, "Kaynak yok."); else { fs_write(d1, f->data, f->size); t_print(t, "Kopyalandı."); }
    }
    else if (!strcmp(c, "ac") || !strcmp(c, "open")) {
        static const char *nm[] = {"notepad", "calc", "paint", "term", "dosyalar", "yilan", "ayarlar", "sistem", "mayin"};
        for (int i = 0; i < APP_COUNT; i++) if (!strcmp(rest, nm[i])) { gui_launch(i, 0); return; }
        char fn[32]; strncpy_s(fn, rest, 32); for (char *q = fn; *q; q++) *q = to_upper_ascii(*q);
        if (fs_find(fn)) gui_launch(APP_NOTEPAD, fn); else t_print(t, "Uygulama/dosya bulunamadı.");
    }
    else if (!strcmp(c, "hesapla") || !strcmp(c, "calc")) {
        char b[200] = ""; for (int i = 1; i < n; i++) { strncpy_s(b + strlen(b), a[i], 200 - strlen(b)); strncpy_s(b + strlen(b), " ", 200 - strlen(b)); }
        const char *pp = b; int err = 0; double v = ev_expr(&pp, &err); skipws(&pp); if (*pp) err = 1;
        if (err) t_print(t, "Hata: geçersiz ifade."); else { char o[40]; fmt_double(v, o, 40); t_print(t, o); }
    }
    else if (!strcmp(c, "klavye")) { if (!strcmp(rest, "us")) g_layout = 1; else if (!strcmp(rest, "tr")) g_layout = 0; t_printf(t, "Klavye: %s", g_layout ? "US" : "TR-Q"); }
    else if (!strcmp(c, "yenidenbaslat") || !strcmp(c, "reboot")) plat_reboot();
    else if (!strcmp(c, "kapat") || !strcmp(c, "shutdown") || !strcmp(c, "poweroff")) plat_shutdown();
    else t_printf(t, "Bilinmeyen komut: %s  ('yardim' yazın)", c);
}
static void t_printf(Term *t, const char *f, ...) {
    char b[TC]; va_list ap; va_start(ap, f);
    unsigned long long v[5]; for (int i = 0; i < 5; i++) v[i] = va_arg(ap, unsigned long long);
    ksnprintf(b, sizeof b, f, v[0], v[1], v[2], v[3], v[4]); va_end(ap); t_print(t, b);
}
static void term_init(Window *w, const char *a) {
    Term *t = kcalloc(sizeof *t); t->ln = kcalloc(TL * TC); w->st = t;
    t_print(t, "ABRA OS " ABRA_VERSION " terminal. Komutlar için 'yardim' yazın.");
}
static void term_close(Window *w) { Term *t = w->st; kfree(t->ln); kfree(t); }
static void term_draw(Window *w, int x, int y, int cw, int ch) {
    Term *t = w->st; int s = g_scale, fh = CH(s), fw = CW(s), rows = ch / fh;
    gfx_fill(x, y, cw, ch, RGB(0x0C, 0x12, 0x22));
    char il[220]; ksnprintf(il, sizeof il, "abra> %s", t->inp);
    int total = t->nl + 1, first = total - rows - t->sb; if (first < 0) first = 0;
    for (int r = 0; r < rows && first + r < total; r++) {
        int li = first + r;
        if (li < t->nl) gfx_text(x + S(4), y + r * fh, t->ln[li], RGB(0xC8, 0xE8, 0xC8), s);
        else { gfx_text(x + S(4), y + r * fh, il, RGB(0xFF, 0xFF, 0x90), s); gfx_fill(x + S(4) + gfx_text_w(il, s), y + r * fh + fh - S(4), fw, S(3), RGB(0xFF, 0xFF, 0x90)); }
    }
}
static void term_key(Window *w, const KeyEvent *k) {
    Term *t = w->st; uint32_t c = k->key; t->sb = 0;
    if (c == K_ENTER) {
        char b[220]; ksnprintf(b, sizeof b, "abra> %s", t->inp); t_putline(t, b);
        if (t->il) { memmove(t->hist[1], t->hist[0], 15 * 200); strncpy_s(t->hist[0], t->inp, 200); if (t->nh < 16) t->nh++; }
        char cmd[200]; strncpy_s(cmd, t->inp, 200); t->il = 0; t->inp[0] = 0; t->hp = -1;
        term_cmd(w, t, cmd);
    } else if (c == K_BKSP) { while (t->il > 0) { t->il--; if (((uint8_t)t->inp[t->il] & 0xC0) != 0x80) break; } t->inp[t->il] = 0; }
    else if (c == K_UP) { if (t->hp + 1 < t->nh) { t->hp++; strncpy_s(t->inp, t->hist[t->hp], 200); t->il = strlen(t->inp); } }
    else if (c == K_DOWN) { if (t->hp > 0) { t->hp--; strncpy_s(t->inp, t->hist[t->hp], 200); t->il = strlen(t->inp); } else { t->hp = -1; t->il = 0; t->inp[0] = 0; } }
    else if (c == K_PGUP) t->sb += 5; else if (c == K_PGDN) { t->sb -= 5; if (t->sb < 0) t->sb = 0; }
    else if ((k->mods & MOD_CTRL) && c == 'l') t->nl = 0;
    else if ((k->mods & MOD_CTRL) && c == 'c') { if (net_ping_busy()) t_print(t, "^C"); }
    else if ((k->mods & MOD_CTRL) && c == 'v') { for (const char *p = g_clip; *p && *p != '\n' && t->il < 190; p++) t->inp[t->il++] = *p; t->inp[t->il] = 0; }
    else if (c >= 32 && c < 0x250 && !(k->mods & MOD_CTRL) && t->il < 190) { t->il += utf8_encode(c, t->inp + t->il); t->inp[t->il] = 0; }
    gui_inv_win(w);
}
static void term_mouse(Window *w, int mx, int my, int b, int ev, int wh) { if (ev == EV_WHEEL) { Term *t = w->st; t->sb += wh < 0 ? 3 : -3; if (t->sb < 0) t->sb = 0; gui_inv_win(w); } }
static void term_tick(Window *w, uint64_t ms) {
    Term *t = w->st; (void)ms; char l[120]; int r = 0, got = 0;
    while ((r = net_ping_step(l, sizeof l)) == 1) { t_print(t, l); got = 1; }
    if (got || r < 0) { t->sb = 0; gui_inv_win(w); }
}

// ---------------- DOSYALAR ----------------
typedef struct { int sel; uint64_t lastclk; int lastsel; } Files;
static void files_init(Window *w, const char *a) { w->st = kcalloc(sizeof(Files)); ((Files *)w->st)->sel = 0; }
static void files_close(Window *w) { kfree(w->st); }
static int files_list(int *idx) { int n = 0; for (int i = 0; i < FS_MAX; i++) if (g_files[i].used) idx[n++] = i; return n; }
static void files_draw(Window *w, int x, int y, int cw, int ch) {
    Files *f = w->st; int s = g_scale, fh = CH(s) + S(4), idx[FS_MAX], n = files_list(idx);
    gfx_fill(x, y, cw, fh, RGB(0xB8, 0xC4, 0xE8)); gfx_text(x + S(8), y + S(2), "Ad", C_TEXT, s); gfx_text(x + cw - S(130), y + S(2), "Boyut", C_TEXT, s);
    if (f->sel >= n) f->sel = n ? n - 1 : 0;
    for (int i = 0; i < n; i++) {
        int ry = y + fh + i * fh; if (ry + fh > y + ch - fh) break;
        if (i == f->sel) gfx_fill(x, ry, cw, fh, C_TITLE);
        uint32_t col = i == f->sel ? RGB(255, 255, 255) : C_TEXT; char sz[24];
        gfx_text(x + S(8), ry + S(2), g_files[idx[i]].name, col, s); ksnprintf(sz, sizeof sz, "%u B", g_files[idx[i]].size); gfx_text(x + cw - S(130), ry + S(2), sz, col, s);
    }
    gfx_fill(x, y + ch - fh, cw, fh, RGB(0xB8, 0xC4, 0xE8));
    gfx_text(x + S(8), y + ch - fh + S(2), "Enter: aç   N: yeni   Del: sil", C_TEXT, s);
}
static void files_open(Files *f) { int idx[FS_MAX], n = files_list(idx); if (f->sel < n) gui_launch(APP_NOTEPAD, g_files[idx[f->sel]].name); }
static void files_key(Window *w, const KeyEvent *k) {
    Files *f = w->st; int idx[FS_MAX], n = files_list(idx);
    if (k->key == K_UP && f->sel > 0) f->sel--; else if (k->key == K_DOWN && f->sel + 1 < n) f->sel++;
    else if (k->key == K_ENTER) files_open(f);
    else if (k->key == K_DEL && f->sel < n) fs_delete(g_files[idx[f->sel]].name);
    else if (k->key == 'n') { char nm[32]; for (int i = 1; i < 99; i++) { ksnprintf(nm, sizeof nm, "YENI%d.TXT", i); if (!fs_find(nm)) break; } fs_write(nm, "", 0); gui_launch(APP_NOTEPAD, nm); }
    gui_inv_win(w);
}
static void files_mouse(Window *w, int mx, int my, int b, int ev, int wh) {
    if (ev != EV_DOWN) return; Files *f = w->st; int fh = CH(g_scale) + S(4), i = (my - fh) / fh, idx[FS_MAX], n = files_list(idx);
    if (my >= fh && i >= 0 && i < n) { uint64_t now = gui_now(); if (i == f->lastsel && now - f->lastclk < 500) files_open(f); f->sel = i; f->lastsel = i; f->lastclk = now; }
    gui_inv_win(w);
}

// ---------------- YILAN ----------------
#define GW 26
#define GH 18
typedef struct { int bx[GW * GH], by[GW * GH], len, dx, dy, ndx, ndy, fx, fy, alive, score, started; uint64_t last; uint32_t seed; } Snake;
static int srnd(Snake *s, int m) { s->seed = s->seed * 1103515245u + 12345u; return (s->seed >> 16) % m; }
static void snake_reset(Snake *s) {
    s->len = 3; for (int i = 0; i < 3; i++) { s->bx[i] = 8 - i; s->by[i] = 9; } s->dx = s->ndx = 1; s->dy = s->ndy = 0; s->alive = 1; s->score = 0; s->started = 0;
    s->fx = 18; s->fy = 9;
}
static void snake_init(Window *w, const char *a) { Snake *s = kcalloc(sizeof *s); s->seed = (uint32_t)plat_ms() + 7; snake_reset(s); w->st = s; }
static void snake_close(Window *w) { kfree(w->st); }
static void snake_tick(Window *w, uint64_t ms) {
    Snake *s = w->st; if (!s->alive || !s->started || ms - s->last < 120) return; s->last = ms;
    s->dx = s->ndx; s->dy = s->ndy; int nx = s->bx[0] + s->dx, ny = s->by[0] + s->dy;
    if (nx < 0 || ny < 0 || nx >= GW || ny >= GH) { s->alive = 0; gui_inv_win(w); return; }
    for (int i = 0; i < s->len - 1; i++) if (s->bx[i] == nx && s->by[i] == ny) { s->alive = 0; gui_inv_win(w); return; }
    int eat = nx == s->fx && ny == s->fy;
    int tl = s->len; if (eat && tl < GW * GH) { s->len++; s->score += 10; }
    for (int i = s->len - 1; i > 0; i--) { s->bx[i] = s->bx[i - 1]; s->by[i] = s->by[i - 1]; } s->bx[0] = nx; s->by[0] = ny;
    if (eat) for (int t = 0; t < 500; t++) { int fx = srnd(s, GW), fy = srnd(s, GH), ok = 1; for (int i = 0; i < s->len; i++) if (s->bx[i] == fx && s->by[i] == fy) ok = 0; if (ok) { s->fx = fx; s->fy = fy; break; } }
    gui_inv_win(w);
}
static void snake_draw(Window *w, int x, int y, int cw, int ch) {
    Snake *s = w->st; int hh = CH(g_scale) + S(6), cs = (cw / GW) < ((ch - hh) / GH) ? cw / GW : (ch - hh) / GH; if (cs < 4) cs = 4;
    int ox = x + (cw - cs * GW) / 2, oy = y + hh;
    gfx_fill(x, y, cw, ch, RGB(0x10, 0x20, 0x18)); gfx_fill(ox, oy, cs * GW, cs * GH, RGB(0x18, 0x34, 0x24));
    char t[80]; ksnprintf(t, sizeof t, "Puan: %d   %s", s->score, !s->alive ? "OYUN BİTTİ - Enter: yeniden" : !s->started ? "Ok tuşlarıyla başla" : "");
    gfx_text(x + S(8), y + S(3), t, RGB(0xE0, 0xFF, 0xE0), g_scale);
    gfx_fill(ox + s->fx * cs + 1, oy + s->fy * cs + 1, cs - 2, cs - 2, RGB(0xFF, 0x50, 0x50));
    for (int i = 0; i < s->len; i++) gfx_fill(ox + s->bx[i] * cs + 1, oy + s->by[i] * cs + 1, cs - 2, cs - 2, i ? RGB(0x50, 0xE0, 0x70) : RGB(0xB0, 0xFF, 0xB0));
}
static void snake_key(Window *w, const KeyEvent *k) {
    Snake *s = w->st; uint32_t c = k->key;
    if (!s->alive) { if (c == K_ENTER) snake_reset(s); gui_inv_win(w); return; }
    if (c == K_UP && s->dy == 0) { s->ndx = 0; s->ndy = -1; s->started = 1; } else if (c == K_DOWN && s->dy == 0) { s->ndx = 0; s->ndy = 1; s->started = 1; }
    else if (c == K_LEFT && s->dx == 0) { s->ndx = -1; s->ndy = 0; s->started = 1; } else if (c == K_RIGHT && s->dx == 0) { s->ndx = 1; s->ndy = 0; s->started = 1; }
    gui_inv_win(w);
}

// ---------------- AYARLAR ----------------
typedef struct { int x, y, w, h, id; const char *lbl; } Btn;
static int set_layout(Btn *b, int x, int y, int cw) {
    int n = 0, bw = S(78), bh = S(28), rowh = S(54); (void)cw;
    for (int i = 0; i < 4; i++) { static const char *l[] = {"1x", "2x", "3x", "4x"}; b[n++] = (Btn){x + S(190) + i * (bw + S(6)), y + S(2), bw, bh, 10 + i, l[i]}; }
    for (int i = 0; i < 4; i++) { static const char *l[] = {"Okyanus", "Orman", "Batım", "Grafit"}; b[n++] = (Btn){x + S(190) + i * (bw + S(6)), y + rowh + S(2), bw, bh, 20 + i, l[i]}; }
    b[n++] = (Btn){x + S(190), y + 2 * rowh + S(2), bw, bh, 30, "TR-Q"}; b[n++] = (Btn){x + S(190) + bw + S(6), y + 2 * rowh + S(2), bw, bh, 31, "US"};
    for (int i = 0; i < 4; i++) { static const char *l[] = {"1", "2", "3", "4"}; b[n++] = (Btn){x + S(190) + i * (bw + S(6)), y + 3 * rowh + S(2), bw, bh, 40 + i, l[i]}; }
    b[n++] = (Btn){x + S(190), y + 4 * rowh + S(2), S(40), bh, 50, "-"}; b[n++] = (Btn){x + S(190) + S(100), y + 4 * rowh + S(2), S(40), bh, 51, "+"};
    return n;
}
static void set_init(Window *w, const char *a) {}
static void set_draw(Window *w, int x, int y, int cw, int ch) {
    int s = g_scale; Btn b[24]; int n = set_layout(b, x + S(10), y + S(14), cw), rowh = S(54);
    static const char *lab[] = {"Arayüz ölçeği", "Masaüstü teması", "Klavye düzeni", "Fare hızı", "Saat dilimi (UTC)"};
    for (int i = 0; i < 5; i++) gfx_text(x + S(12), y + S(14) + i * rowh + S(6), lab[i], C_TEXT, s);
    for (int i = 0; i < n; i++) {
        int on = (b[i].id >= 10 && b[i].id < 14 && g_scale == b[i].id - 9) || (b[i].id >= 20 && b[i].id < 24 && (int)g_theme == b[i].id - 20) ||
                 (b[i].id == 30 && g_layout == 0) || (b[i].id == 31 && g_layout == 1) || (b[i].id >= 40 && b[i].id < 44 && g_mouse_speed == b[i].id - 39);
        if (on) gfx_rrect(b[i].x, b[i].y, b[i].w, b[i].h, S(6), RGB(0x4E, 0x86, 0xE8), RGB(0x2A, 0x5B, 0xC6), 255);
        else { gfx_rrect(b[i].x, b[i].y, b[i].w, b[i].h, S(6), RGB(0xFF, 0xFF, 0xFF), RGB(0xF0, 0xF3, 0xFA), 255); gfx_frame(b[i].x, b[i].y, b[i].w, b[i].h, RGB(0xC2, 0xCC, 0xDF), 1); }
        gfx_text(b[i].x + (b[i].w - gfx_text_w(b[i].lbl, s)) / 2, b[i].y + (b[i].h - CH(s)) / 2, b[i].lbl, on ? RGB(255, 255, 255) : C_TEXT, s);
    }
    char t[16]; ksnprintf(t, sizeof t, "%s%d", g_tz_hours >= 0 ? "+" : "", g_tz_hours);
    gfx_text(x + S(10) + S(190) + S(48), y + S(14) + 4 * rowh + S(6), t, C_TEXT, s);
    gfx_text(x + S(12), y + S(14) + 5 * rowh + S(8), "Ayarlar RAM'de tutulur; yeniden açılışta sıfırlanır.", RGB(0x50, 0x50, 0x60), s);
}
static void set_mouse(Window *w, int mx, int my, int btn, int ev, int wh) {
    if (ev != EV_DOWN) return; int x, y, cw, ch; client_rect(w, &x, &y, &cw, &ch);
    Btn b[24]; int n = set_layout(b, S(10), S(14), cw);
    for (int i = 0; i < n; i++) if (mx >= b[i].x && mx < b[i].x + b[i].w && my >= b[i].y && my < b[i].y + b[i].h) {
        int id = b[i].id;
        if (id >= 10 && id < 14) gui_set_scale(id - 9); else if (id >= 20 && id < 24) gui_set_theme(id - 20);
        else if (id == 30) g_layout = 0; else if (id == 31) g_layout = 1; else if (id >= 40 && id < 44) g_mouse_speed = id - 39;
        else if (id == 50 && g_tz_hours > -12) g_tz_hours--; else if (id == 51 && g_tz_hours < 14) g_tz_hours++;
        gui_inv_win(w);
    }
}

// ---------------- SISTEM ----------------
static void sys_init(Window *w, const char *a) {}
static void sys_tick(Window *w, uint64_t ms) {}
static void sys_draw(Window *w, int x, int y, int cw, int ch) {
    int s = g_scale, fh = CH(s) + S(4), yy = y + S(10); char b[120], cpu[64]; cpu_brand(cpu);
    gfx_text(x + S(12), yy, "ABRA OS " ABRA_VERSION, C_TITLE, s * 2); yy += CH(s * 2) + S(8);
    uint64_t sec = plat_ms() / 1000;
    const char *l[8]; ksnprintf(b, sizeof b, "Önyükleme: %s", plat_name()); gfx_text(x + S(12), yy, b, C_TEXT, s); yy += fh;
    ksnprintf(b, sizeof b, "İşlemci  : %s", cpu); gfx_text(x + S(12), yy, b, C_TEXT, s); yy += fh;
    ksnprintf(b, sizeof b, "Ekran    : %d x %d", gfx_w, gfx_h); gfx_text(x + S(12), yy, b, C_TEXT, s); yy += fh;
    ksnprintf(b, sizeof b, "Bellek   : %d MB boş / %d MB", (int)(heap_free_bytes() >> 20), (int)(heap_total_bytes() >> 20)); gfx_text(x + S(12), yy, b, C_TEXT, s); yy += fh;
    { char ub[160]; usb_info(ub, sizeof ub); gfx_text(x + S(12), yy, ub, C_TEXT, s); yy += fh; }
    ksnprintf(b, sizeof b, "Çalışma  : %d dk %d sn", (int)(sec / 60), (int)(sec % 60)); gfx_text(x + S(12), yy, b, C_TEXT, s); yy += fh * 2; (void)l;
    gfx_text(x + S(12), yy, "Yazı tipi: JetBrains Mono (SIL OFL 1.1)", RGB(0x50, 0x50, 0x60), s);
}
const AppDef app_term = {"Terminal", "TRM", RGB(0x20, 0x30, 0x20), 780, 460, term_init, term_draw, term_key, term_mouse, term_tick, term_close};
const AppDef app_files = {"Dosyalar", "FIL", RGB(0xE0, 0xC0, 0x40), 460, 340, files_init, files_draw, files_key, files_mouse, 0, files_close};
const AppDef app_snake = {"Yılan", "SNK", RGB(0x30, 0xB0, 0x50), 560, 460, snake_init, snake_draw, snake_key, 0, snake_tick, snake_close};
const AppDef app_settings = {"Ayarlar", "SET", RGB(0x70, 0x80, 0xA0), 600, 360, set_init, set_draw, 0, set_mouse, 0, 0};
const AppDef app_system = {"Sistem", "SYS", RGB(0x90, 0x60, 0xC0), 560, 310, sys_init, sys_draw, 0, 0, sys_tick, 0};
