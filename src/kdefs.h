// ABRA OS - ortak tanimlar
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <stdarg.h>

#define ABRA_VERSION "1.1"
#define ABRA_MAGIC 0x41425241u

typedef struct HostOps {           // yalnizca test harness'i (platform==2)
    int      (*poll_key)(uint32_t *key, uint32_t *mods);
    int      (*poll_mouse)(int *x, int *y, int *btn, int *wheel);
    uint64_t (*ms)(void);
    void     (*frame)(int n);      // her dongude cagrilir
    void     (*shutdown)(int code);
} HostOps;

typedef struct BootInfo {          // yerlesim stage2.S ile ayni olmali!
    uint32_t magic;      // 0
    uint32_t platform;   // 4   0=BIOS 1=UEFI 2=HOST
    uint64_t fb_base;    // 8
    uint32_t fb_w;       // 16
    uint32_t fb_h;       // 20
    uint32_t fb_pitch;   // 24  bayt
    uint8_t  rs, gs, bs; // 28,29,30
    uint8_t  blt_only;   // 31
    uint64_t heap_base;  // 32
    uint64_t heap_size;  // 40
    uint64_t efi_st;     // 48
    uint64_t efi_handle; // 56
    HostOps *host;       // 64
    uint64_t reserved;   // 72
} BootInfo;

// ---- klavye ----
enum {
    K_BKSP = 8, K_TAB = 9, K_ENTER = 10, K_ESC = 27,
    K_UP = 0x101, K_DOWN, K_LEFT, K_RIGHT, K_HOME, K_END, K_PGUP, K_PGDN, K_DEL, K_INS,
    K_F1 = 0x120, K_F2, K_F3, K_F4, K_F5, K_F6, K_F7, K_F8, K_F9, K_F10, K_F11, K_F12
};
#define MOD_SHIFT 1
#define MOD_CTRL  2
#define MOD_ALT   4
typedef struct { uint32_t key; uint32_t mods; } KeyEvent;

// ---- lib ----
void *memcpy(void *d, const void *s, size_t n);
void *memset(void *d, int c, size_t n);
void *memmove(void *d, const void *s, size_t n);
int   memcmp(const void *a, const void *b, size_t n);
size_t strlen(const char *s);
int   strcmp(const char *a, const char *b);
int   strncmp(const char *a, const char *b, size_t n);
char *strncpy_s(char *d, const char *s, size_t n);   // her zaman NUL ile biter
int   ksnprintf(char *buf, size_t n, const char *fmt, ...);
void  heap_init(void *base, size_t size);
void *kmalloc(size_t n);
void *kcalloc(size_t n);
void  kfree(void *p);
size_t heap_free_bytes(void);
size_t heap_total_bytes(void);
int   utf8_decode(const char **p);                   // codepoint dondurur
int   utf8_encode(uint32_t cp, char *out);           // yazilan bayt
uint32_t tr_upper(uint32_t c);
uint32_t tr_lower(uint32_t c);
int   to_upper_ascii(int c);

// ---- grafik ----
extern int gfx_w, gfx_h;
void gfx_init(BootInfo *bi);
void gfx_clip_set(int x, int y, int w, int h);
void gfx_clip_reset(void);
void gfx_fill(int x, int y, int w, int h, uint32_t rgb);
void gfx_frame(int x, int y, int w, int h, uint32_t rgb, int t);
void gfx_hline(int x, int y, int w, uint32_t rgb);
void gfx_vline(int x, int y, int h, uint32_t rgb);
void gfx_line(int x0, int y0, int x1, int y1, uint32_t rgb, int thick);
void gfx_glyph(int x, int y, uint32_t cp, uint32_t rgb, int sc);
void gfx_text(int x, int y, const char *utf8, uint32_t rgb, int sc);
int  gfx_text_w(const char *utf8, int sc);
void gfx_blit(int dx, int dy, const uint32_t *src, int sw, int sh, int sx, int sy, int w, int h);
uint32_t gfx_mix(uint32_t a, uint32_t b, uint32_t t);
void gfx_px(int x, int y, uint32_t rgb, int a);
void gfx_fill_a(int x, int y, int w, int h, uint32_t rgb, int a);
void gfx_rrect(int x, int y, int w, int h, int r, uint32_t c0, uint32_t c1, int a);
void gfx_rrect4(int x, int y, int w, int h, int rt, int rb, uint32_t c0, uint32_t c1, int a);
void gfx_circle(int cx, int cy, int r, uint32_t col, int a);
void gfx_mark(int x, int y, int w, int h);
void gfx_mark_all(void);
void gfx_present(void);
void gfx_set_cursor(int x, int y, int scale);
uint32_t gfx_get_pixel(int x, int y);
#define CW(sc) (9 * (sc))
#define CH(sc) (18 * (sc))
#define RGB(r,g,b) ((uint32_t)(((r)<<16)|((g)<<8)|(b)))

// ---- platform ----
typedef struct { int dx, dy, wheel; int ax, ay; int absolute; int btn; } MouseEvt;
typedef struct { int year, mon, day, hour, min, sec; } TimeInfo;
extern int g_platform;
void     plat_init(BootInfo *bi);
int      plat_poll_key(KeyEvent *k);
int      plat_poll_mouse(MouseEvt *m);
uint64_t plat_ms(void);
void     plat_idle(void);
void     plat_get_time(TimeInfo *t);
void     plat_reboot(void);
void     plat_shutdown(void);
void     plat_frame_hook(int n);
extern int g_layout;        // 0 = TR-Q, 1 = US
extern int g_mouse_speed;
extern int g_tz_hours;
const char *plat_name(void);
void     cpu_brand(char *out);
void     kpanic_screen(const char *msg, uint64_t a, uint64_t b, uint64_t c);

// ---- ag (net.c) ----
extern uint8_t my_mac[6];
extern int net_err;
void     net_init(void);
void     net_poll(void);
void     net_tick(void);
int      net_ready(void);
void     net_cfg(char *buf, int n);
int      net_ping_start(const char *host, int count);
int      net_ping_step(char *out, int n);
int      net_ping_busy(void);
uint32_t pci_read32(int bus, int dev, int fn, int off);
void     pci_write32(int bus, int dev, int fn, int off, uint32_t v);
int      pci_find(uint16_t vendor, uint16_t device, int *ob, int *od, int *of);
void     pci_enable(int bus, int dev, int fn, uint32_t bits);

// ---- RAM dosya sistemi ----
#define FS_MAX 64
typedef struct { char name[32]; uint8_t *data; uint32_t size, cap; bool used; } FsFile;
extern FsFile g_files[FS_MAX];
void fs_init(void);
FsFile *fs_find(const char *name);
FsFile *fs_create(const char *name);
int  fs_write(const char *name, const void *data, uint32_t n);
int  fs_delete(const char *name);

// ---- GUI ----
struct Window;
typedef struct AppDef {
    const char *name, *code; uint32_t color; int defw, defh;
    void (*init)(struct Window *, const char *arg);
    void (*draw)(struct Window *, int x, int y, int w, int h);
    void (*key)(struct Window *, const KeyEvent *);
    void (*mouse)(struct Window *, int mx, int my, int btn, int ev, int wheel);
    void (*tick)(struct Window *, uint64_t ms);
    void (*close)(struct Window *);
} AppDef;
typedef struct Window {
    int x, y, w, h; char title[48]; const AppDef *app; void *st;
    bool alive, minimized, maximized; int rx, ry, rw, rh;
} Window;
enum { EV_MOVE, EV_DOWN, EV_UP, EV_WHEEL };
extern int g_scale;
extern uint32_t g_theme;
Window *gui_launch(int app, const char *arg);
void gui_close(Window *w);
void gui_invalidate(void);
void gui_set_title(Window *w, const char *t);
int  app_count(void);
const AppDef *app_def(int i);
void gui_run(void);
void gui_set_scale(int s);
void gui_set_theme(int t);
uint64_t gui_now(void);
extern const AppDef *g_apps[];
enum { APP_NOTEPAD, APP_CALC, APP_PAINT, APP_TERM, APP_FILES, APP_SNAKE, APP_SETTINGS, APP_SYSTEM, APP_MINES, APP_COUNT };
// renkler
#define C_WIN_BG   RGB(0xEE,0xF2,0xF8)
#define C_WIN_FRM  RGB(0x16,0x24,0x5A)
#define C_TITLE    RGB(0x33,0x66,0xD8)
#define C_TITLE_IN RGB(0x8E,0x9A,0xB4)
#define C_TEXT     RGB(0x16,0x1C,0x2C)
void gui_inv_rect(int x, int y, int w, int h);
void gui_inv_win(Window *w);
#define S(x) ((x) * g_scale)
void client_rect(const Window *w, int *x, int *y, int *cw, int *ch);
void plat_efi_prepare(BootInfo *bi);
extern char g_clip[2048];

// ---- USB (usb.c) ----
void usb_init(void);
void usb_poll(void);
int  usb_kbd_present(void);
int  usb_mouse_present(void);
void usb_info(char *out, int n);
void plat_usb_sc(uint8_t b);
void plat_usb_mouse(int dx, int dy, int btn, int wheel);
