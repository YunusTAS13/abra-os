// Ana makinede ISO'ya girecek cekirdek ikilisini (kernel.raw) calistirir; kareleri PPM olarak kaydeder.
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <time.h>
#include <sys/mman.h>
#include <signal.h>
#include <ucontext.h>
#include <unistd.h>

typedef struct HostOps { int (*poll_key)(uint32_t *, uint32_t *); int (*poll_mouse)(int *, int *, int *, int *); uint64_t (*ms)(void); void (*frame)(int); void (*shutdown)(int); } HostOps;
typedef struct BootInfo { uint32_t magic, platform; uint64_t fb_base; uint32_t w, h, pitch; uint8_t rs, gs, bs, blt; uint64_t heap_base, heap_size, efi_st, efi_handle; HostOps *host; uint64_t res; } BootInfo;

static uint32_t *fb; static int W = 1280, H = 720;
static int mx, my, mb, mw, mdirty;
static uint32_t kq[256][2]; static int kh, kt;
static int frame_no;
static const char *outdir = "/tmp/shots";

static void key(uint32_t k, uint32_t m) { kq[kt][0] = k; kq[kt][1] = m; kt = (kt + 1) & 255; }
static void typestr(const char *s) {
    while (*s) { uint8_t c = *s; uint32_t cp;
        if (c < 0x80) { cp = c; s++; } else if ((c & 0xE0) == 0xC0) { cp = ((c & 31) << 6) | (s[1] & 63); s += 2; } else { cp = ((c & 15) << 12) | ((s[1] & 63) << 6) | (s[2] & 63); s += 3; }
        key(cp == '\n' ? 10 : cp, 0); }
}
static void mouse(int x, int y, int b) { mx = x; my = y; mb = b; mdirty = 1; }
static void click(int x, int y) { mouse(x, y, 0); }
static int pk(uint32_t *k, uint32_t *m) { if (kh == kt) return 0; *k = kq[kh][0]; *m = kq[kh][1]; kh = (kh + 1) & 255; return 1; }
static int pm(int *x, int *y, int *b, int *w) { if (!mdirty) return 0; *x = mx; *y = my; *b = mb; *w = mw; mw = 0; mdirty = 0; return 1; }
static uint64_t ms(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1000ull + t.tv_nsec / 1000000; }
static void shot(const char *name) {
    char p[256]; snprintf(p, sizeof p, "%s/%s.ppm", outdir, name); FILE *f = fopen(p, "wb");
    fprintf(f, "P6\n%d %d\n255\n", W, H);
    for (int i = 0; i < W * H; i++) { uint32_t c = fb[i]; fputc(c >> 16, f); fputc(c >> 8, f); fputc(c, f); }
    fclose(f);
}
static void shutdown(int c) { exit(c); }
// senaryo: (kare numarasi, eylem)
static int wait_until;
static uint64_t splash_end;
typedef struct { int f; int type; int a, b; const char *s; } Step;
enum { T_CLICK, T_TYPE, T_KEY, T_SHOT, T_DOWN, T_UP, T_MOVE, T_END, T_KEYM, T_RBTN };
#include "script.h"
static int si;
static void frame(int n) {
    if (n < 0) { static int sf; if (++sf == 40) shot("00_splash"); return; }
    frame_no++;
    while (script[si].type != T_END && frame_no >= script[si].f) {
        Step *s = &script[si++];
        switch (s->type) {
        case T_CLICK: mouse(s->a, s->b, 0); mouse(s->a, s->b, 1); mouse(s->a, s->b, 0); break;
        case T_DOWN: mouse(s->a, s->b, 1); break;
        case T_UP: mouse(s->a, s->b, 0); break;
        case T_RBTN: mouse(s->a, s->b, 2); break;
        case T_MOVE: mouse(s->a, s->b, mb); break;
        case T_TYPE: typestr(s->s); break;
        case T_KEY: key(s->a, 0); break;
        case T_KEYM: key(s->a, s->b); break;
        case T_SHOT: shot(s->s); break;
        }
        if (s->type == T_CLICK) { return; }
    }
    if (script[si].type == T_END) exit(0);
}
static uint8_t *g_img;
static void segv(int s, siginfo_t *si, void *uc) { ucontext_t *u = uc; fprintf(stderr, "SIG%d kare %d rip=%llx off=%llx addr=%p\n", s, frame_no, (unsigned long long)u->uc_mcontext.gregs[REG_RIP], (unsigned long long)(u->uc_mcontext.gregs[REG_RIP] - (long long)g_img), si->si_addr); shot("crash"); _exit(2); }
int main(int argc, char **argv) {
    if (argc > 1) W = atoi(argv[1]); if (argc > 2) H = atoi(argv[2]);
    struct sigaction sa = {0}; sa.sa_sigaction = segv; sa.sa_flags = SA_SIGINFO; sigaction(SIGSEGV, &sa, 0); sigaction(SIGILL, &sa, 0); sigaction(SIGFPE, &sa, 0);
    FILE *f = fopen("build/kernel.raw", "rb"); fseek(f, 0, SEEK_END); long sz = ftell(f); rewind(f);
    uint8_t *raw = malloc(sz); fread(raw, 1, sz, f); fclose(f);
    uint64_t memsz = *(uint64_t *)(raw + 0x18), entry = *(uint64_t *)(raw + 0x30);
    uint8_t *img = mmap(0, memsz, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    memcpy(img, raw, sz); g_img = img;
    fb = calloc(W * H, 4); static HostOps ho; ho.poll_key = pk; ho.poll_mouse = pm; ho.ms = ms; ho.frame = frame; ho.shutdown = shutdown;
    size_t hs = 96 << 20; BootInfo bi = {0};
    bi.magic = 0x41425241; bi.platform = 2; bi.fb_base = (uint64_t)fb; bi.w = W; bi.h = H; bi.pitch = W * 4; bi.rs = 16; bi.gs = 8; bi.bs = 0;
    bi.heap_base = (uint64_t)malloc(hs); bi.heap_size = hs; bi.host = &ho;
    ((void (*)(BootInfo *))(img + entry))(&bi);
    return 0;
}
