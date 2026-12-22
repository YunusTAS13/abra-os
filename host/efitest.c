// Sahte UEFI firmware: gercek BOOTX64.EFI (PE) dosyasini yukler ve efi_entry'yi MS ABI ile cagirir.
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <sys/mman.h>
#include <signal.h>
#include <ucontext.h>
#include <unistd.h>
#define MS __attribute__((ms_abi))
typedef uint64_t U64;
static int W = 1024, H = 768; static uint32_t *fb; static int frame; static int shotn;
static U64 *gop_slots; static uint8_t *gop_mode, *gop_info;
static void shot(const char *n) {
    char p[128]; snprintf(p, sizeof p, "/tmp/shots/efi_%s.ppm", n); FILE *f = fopen(p, "wb"); fprintf(f, "P6\n%d %d\n255\n", W, H);
    for (int i = 0; i < W * H; i++) { uint32_t c = fb[i]; fputc(c & 255, f); fputc(c >> 8, f); fputc(c >> 16, f); }   // BGR 8-bit
    fclose(f); }
// --- sahte servisler
static MS U64 st_locate_proto(const uint32_t *guid, void *reg, void **out) {
    if (guid[0] == 0x9042a9de) { *out = gop_slots; return 0; } return 0x8000000000000014ull; }
static MS U64 st_handle_proto(void *h, const uint32_t *guid, void **out) {
    if (guid[0] == 0x31878c87) { extern U64 sp_slots[]; *out = sp_slots; return 0; }
    return 0x8000000000000003ull; }
static int mouse_state_dirty, mx_, my_, mb_;
static MS U64 sp_reset(void *t, uint8_t e) { return 0; }
static MS U64 sp_get(void *t, int32_t *s) {
    static int last_btn; if (!mouse_state_dirty) return 0x8000000000000006ull;
    mouse_state_dirty = 0; s[0] = mx_; s[1] = my_; s[2] = 0; ((uint8_t *)s)[12] = mb_; ((uint8_t *)s)[13] = 0; mx_ = my_ = 0; return 0; }
U64 sp_slots[4] = {(U64)sp_reset, (U64)sp_get, 0, (U64)(void *)0};
static MS U64 st_lhb(uint32_t type, const uint32_t *g, void *k, U64 *cnt, void ***buf) {
    static void *hs[1] = {(void *)0x1234}; if (g[0] != 0x31878c87) { *cnt = 0; return 0x8000000000000014ull; } *cnt = 1; *buf = hs; return 0; }
static MS U64 st_alloc(uint32_t type, uint32_t mt, U64 pages, U64 *addr) { void *p = aligned_alloc(4096, pages * 4096); if (!p) return 9; *addr = (U64)p; return 0; }
static MS U64 st_stall(U64 us) { usleep(us); return 0; }
static MS U64 st_wd(U64 a, U64 b, U64 c, void *d) { return 0; }
static MS U64 gop_query(void *t, uint32_t n, U64 *sz, uint8_t **info) { static uint8_t inf[40]; memset(inf, 0, 40); int w[3] = {640, 800, 1024}, h[3] = {480, 600, 768};
    *(uint32_t *)(inf + 4) = w[n]; *(uint32_t *)(inf + 8) = h[n]; *(uint32_t *)(inf + 12) = 1; *(uint32_t *)(inf + 32) = w[n]; *sz = 40; *info = inf; return 0; }
static MS U64 gop_setmode(void *t, uint32_t n) { return 0; }
static MS U64 gop_blt(void *t, void *b, uint32_t op, U64 sx, U64 sy, U64 dx, U64 dy, U64 w, U64 h, U64 d) { return 0; }
static MS U64 tin_reset(void *t, uint8_t e) { return 0; }
static const char *typ = "Merhaba EFI!"; static int tp;
static MS U64 tin_read(void *t, uint16_t *k) {
    frame++;
    if (frame == 400) shot("1_desktop");
    if (frame == 410) { mx_ = 40; my_ = 120; mouse_state_dirty = 1; }
    if (frame == 420) { mb_ = 1; mouse_state_dirty = 1; }
    if (frame == 425) { mb_ = 0; mouse_state_dirty = 1; }
    if (frame > 440 && frame < 470 && typ[tp] && frame % 2) { k[0] = 0; k[1] = typ[tp++]; return 0; }
    if (frame == 700) { shot("2_after"); exit(0); }
    return 0x8000000000000006ull; }
static MS U64 co_cursor(void *t, uint8_t e) { return 0; }
static MS void rt_reset(uint32_t t, U64 s, U64 n, void *d) { fprintf(stderr, "ResetSystem(%u)\n", t); exit(0); }
static MS U64 rt_gettime(uint8_t *t, void *c) { *(uint16_t *)t = 2026; t[2] = 12; t[3] = 14; t[4] = 9; t[5] = 41; t[6] = 7; return 0; }
static uint8_t *gimg;
static void segv(int s, siginfo_t *si, void *uc) { ucontext_t *u = uc; fprintf(stderr, "SIG%d koff=%llx addr=%p\n", s, (unsigned long long)(u->uc_mcontext.gregs[REG_RIP] - (long long)gimg - 0x1000), si->si_addr); _exit(2); }
int main(int argc, char **argv) {
    struct sigaction sa = {0}; sa.sa_sigaction = segv; sa.sa_flags = SA_SIGINFO; sigaction(SIGSEGV, &sa, 0); sigaction(SIGILL, &sa, 0); sigaction(SIGBUS, &sa, 0);
    FILE *f = fopen(argv[1], "rb"); fseek(f, 0, SEEK_END); long sz = ftell(f); rewind(f); uint8_t *pe = malloc(sz); fread(pe, 1, sz, f);
    uint32_t pe_off = *(uint32_t *)(pe + 0x3C); uint8_t *nt = pe + pe_off;
    if (memcmp(nt, "PE\0\0", 4)) { fprintf(stderr, "PE imzasi yok\n"); return 1; }
    uint16_t nsec = *(uint16_t *)(nt + 6), optsz = *(uint16_t *)(nt + 20); uint8_t *opt = nt + 24;
    uint32_t entry = *(uint32_t *)(opt + 16), soi = *(uint32_t *)(opt + 56), soh = *(uint32_t *)(opt + 60);
    fprintf(stderr, "PE: magic=%x sections=%d entry=%x sizeofimage=%x subsystem=%d\n", *(uint16_t *)opt, nsec, entry, soi, *(uint16_t *)(opt + 68));
    uint8_t *img = mmap(0, soi + 0x10000, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    img = (uint8_t *)(((uintptr_t)img + 0xFFF) & ~0xFFFul) + 0x1230 * 0;   // yukleme adresi ImageBase'den farkli
    memcpy(img, pe, soh); gimg = img;
    uint8_t *sh = opt + optsz;
    for (int i = 0; i < nsec; i++, sh += 40) { uint32_t vs = *(uint32_t *)(sh + 8), va = *(uint32_t *)(sh + 12), rs = *(uint32_t *)(sh + 16), rp = *(uint32_t *)(sh + 20);
        memcpy(img + va, pe + rp, rs < vs ? rs : vs); }
    fb = calloc(W * H, 4);
    gop_mode = calloc(1, 64); gop_info = calloc(1, 64);
    *(uint32_t *)gop_mode = 3; *(uint32_t *)(gop_mode + 4) = 2; *(U64 *)(gop_mode + 8) = (U64)gop_info; *(U64 *)(gop_mode + 24) = (U64)fb;
    *(uint32_t *)(gop_info + 4) = W; *(uint32_t *)(gop_info + 8) = H; *(uint32_t *)(gop_info + 12) = 1; *(uint32_t *)(gop_info + 32) = W;
    gop_slots = calloc(4, 8); gop_slots[0] = (U64)gop_query; gop_slots[1] = (U64)gop_setmode; gop_slots[2] = (U64)gop_blt; gop_slots[3] = (U64)gop_mode;
    sp_slots[3] = (U64)calloc(1, 64);
    U64 *bs = calloc(64, 8);
    bs[3 + 3 - 1] = (U64)st_alloc; bs[3 + 17 - 1] = (U64)st_handle_proto; bs[3 + 29 - 1] = (U64)st_stall; bs[3 + 30 - 1] = (U64)st_wd;
    bs[3 + 37 - 1] = (U64)st_lhb; bs[3 + 38 - 1] = (U64)st_locate_proto;
    U64 *rt = calloc(32, 8); rt[3] = (U64)rt_gettime; rt[3 + 11 - 1] = (U64)rt_reset;
    U64 *tin = calloc(4, 8); tin[0] = (U64)tin_reset; tin[1] = (U64)tin_read;
    U64 *tout = calloc(12, 8); tout[8] = (U64)co_cursor;
    uint8_t *st = calloc(1, 256);
    *(U64 *)(st + 48) = (U64)tin; *(U64 *)(st + 40) = 0x77; *(U64 *)(st + 64) = (U64)tout; *(U64 *)(st + 88) = (U64)rt; *(U64 *)(st + 96) = (U64)bs;
    typedef U64 MS (*Entry)(void *, void *);
    ((Entry)(img + entry))((void *)0x1, st);
    return 0;
}
