#include "kdefs.h"

__attribute__((visibility("hidden"))) void do_reloc(uint64_t base, uint64_t *r, uint64_t *end) {
    for (; r < end; r += 3)
        if ((r[1] & 0xffffffffu) == 8) *(uint64_t *)(base + r[0]) = base + r[2];
}

void *memcpy(void *d, const void *s, size_t n) {
    void *r = d;
    asm volatile("rep movsb" : "+D"(d), "+S"(s), "+c"(n) : : "memory");
    return r;
}
void *memset(void *d, int c, size_t n) {
    void *r = d;
    asm volatile("rep stosb" : "+D"(d), "+c"(n) : "a"(c) : "memory");
    return r;
}
void *memmove(void *d, const void *s, size_t n) {
    uint8_t *a = d; const uint8_t *b = s;
    if (a < b || a >= b + n) return memcpy(d, s, n);
    while (n--) a[n] = b[n];
    return d;
}
int memcmp(const void *a, const void *b, size_t n) {
    const uint8_t *x = a, *y = b;
    for (size_t i = 0; i < n; i++) if (x[i] != y[i]) return x[i] - y[i];
    return 0;
}
size_t strlen(const char *s) { size_t n = 0; while (s[n]) n++; return n; }
int strcmp(const char *a, const char *b) {
    while (*a && *a == *b) { a++; b++; }
    return (uint8_t)*a - (uint8_t)*b;
}
int strncmp(const char *a, const char *b, size_t n) {
    while (n && *a && *a == *b) { a++; b++; n--; }
    return n ? (uint8_t)*a - (uint8_t)*b : 0;
}
char *strncpy_s(char *d, const char *s, size_t n) {
    size_t i = 0;
    if (!n) return d;
    for (; i + 1 < n && s[i]; i++) d[i] = s[i];
    d[i] = 0;
    return d;
}
int to_upper_ascii(int c) { return (c >= 'a' && c <= 'z') ? c - 32 : c; }

// ---- Turkce buyuk/kucuk harf ----
uint32_t tr_upper(uint32_t c) {
    switch (c) {
    case 'i': return 0x130; case 0x131: return 'I';
    case 0xE7: return 0xC7; case 0x11F: return 0x11E; case 0xF6: return 0xD6;
    case 0x15F: return 0x15E; case 0xFC: return 0xDC;
    }
    if (c >= 'a' && c <= 'z') return c - 32;
    return c;
}
uint32_t tr_lower(uint32_t c) {
    switch (c) {
    case 'I': return 0x131; case 0x130: return 'i';
    case 0xC7: return 0xE7; case 0x11E: return 0x11F; case 0xD6: return 0xF6;
    case 0x15E: return 0x15F; case 0xDC: return 0xFC;
    }
    if (c >= 'A' && c <= 'Z') return c + 32;
    return c;
}

int utf8_decode(const char **pp) {
    const uint8_t *p = (const uint8_t *)*pp;
    int c = *p;
    if (!c) return 0;
    if (c < 0x80) { *pp += 1; return c; }
    int count = c >= 0xC2 && c <= 0xDF ? 2 :
                c >= 0xE0 && c <= 0xEF ? 3 :
                c >= 0xF0 && c <= 0xF4 ? 4 : 0;
    if (count) {
        uint32_t cp = c & (0x7F >> count);
        for (int i = 1; i < count; i++) {
            if ((p[i] & 0xC0) != 0x80) goto invalid;
            cp = (cp << 6) | (p[i] & 0x3F);
        }
        if ((count == 3 && cp < 0x800) || (count == 4 && cp < 0x10000) ||
            (cp >= 0xD800 && cp <= 0xDFFF) || cp > 0x10FFFF) goto invalid;
        *pp += count; return cp;
    }
invalid:
    *pp += 1; return '?';
}
int utf8_encode(uint32_t cp, char *o) {
    if (cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) cp = '?';
    if (cp < 0x80) { o[0] = cp; return 1; }
    if (cp < 0x800) { o[0] = 0xC0 | (cp >> 6); o[1] = 0x80 | (cp & 0x3F); return 2; }
    if (cp >= 0x10000) {
        o[0] = 0xF0 | (cp >> 18); o[1] = 0x80 | ((cp >> 12) & 0x3F);
        o[2] = 0x80 | ((cp >> 6) & 0x3F); o[3] = 0x80 | (cp & 0x3F); return 4;
    }
    o[0] = 0xE0 | (cp >> 12); o[1] = 0x80 | ((cp >> 6) & 0x3F); o[2] = 0x80 | (cp & 0x3F); return 3;
}

// ---- yigin (first-fit, birlestirmeli) ----
typedef struct HB { size_t size; struct HB *next; int free; int pad; uint64_t reserved; } HB;
_Static_assert(sizeof(HB) % 16 == 0, "Heap header must preserve 16-byte alignment");
static HB *heap_head; static size_t heap_tot;
void heap_init(void *base, size_t size) {
    heap_head = 0; heap_tot = 0;
    if (!base || (uintptr_t)base > UINTPTR_MAX - 15) return;
    uintptr_t b = ((uintptr_t)base + 15) & ~(uintptr_t)15;
    size_t skip = b - (uintptr_t)base;
    if (size < skip || size - skip < sizeof(HB)) return;
    size -= skip;
    heap_head = (HB *)b; heap_head->size = size - sizeof(HB); heap_head->next = 0; heap_head->free = 1;
    heap_tot = size;
}
void *kmalloc(size_t n) {
    if (n > SIZE_MAX - 15) return 0;
    n = (n + 15) & ~(size_t)15; if (!n) n = 16;
    for (HB *b = heap_head; b; b = b->next) {
        if (!b->free || b->size < n) continue;
        if (b->size - n >= sizeof(HB) + 32) {
            HB *r = (HB *)((uint8_t *)(b + 1) + n);
            r->size = b->size - n - sizeof(HB); r->next = b->next; r->free = 1;
            b->size = n; b->next = r;
        }
        b->free = 0;
        return b + 1;
    }
    return 0;
}
void *kcalloc(size_t n) { void *p = kmalloc(n); if (p) memset(p, 0, n); return p; }
void kfree(void *p) {
    if (!p) return;
    HB *b = (HB *)p - 1; b->free = 1;
    for (HB *c = heap_head; c; c = c->next)
        while (c->free && c->next && c->next->free) { c->size += sizeof(HB) + c->next->size; c->next = c->next->next; }
}
size_t heap_free_bytes(void) { size_t s = 0; for (HB *b = heap_head; b; b = b->next) if (b->free) s += b->size; return s; }
size_t heap_total_bytes(void) { return heap_tot; }

// ---- ksnprintf ----
static void fmt_num(char *tmp, int *len, unsigned long long v, int base, int up) {
    const char *dg = up ? "0123456789ABCDEF" : "0123456789abcdef";
    int n = 0; char r[32];
    if (!v) r[n++] = '0';
    while (v) { r[n++] = dg[v % base]; v /= base; }
    for (int i = 0; i < n; i++) tmp[i] = r[n - 1 - i];
    *len = n;
}
int ksnprintf(char *buf, size_t n, const char *f, ...) {
    va_list ap; va_start(ap, f);
    size_t o = 0;
#define PUT(ch) do { if (o + 1 < n) buf[o] = (ch); o++; } while (0)
    for (; *f; f++) {
        if (*f != '%') { PUT(*f); continue; }
        f++;
        int zero = 0, w = 0, lng = 0, left = 0;
        if (*f == '-') { left = 1; f++; }
        if (*f == '0') { zero = 1; f++; }
        while (*f >= '0' && *f <= '9') w = w * 10 + (*f++ - '0');
        while (*f == 'l') { lng++; f++; }
        char tmp[40]; int len = 0; const char *s = 0; int neg = 0;
        switch (*f) {
        case 'd': { long long v = lng ? va_arg(ap, long long) : va_arg(ap, int);
            unsigned long long u = v < 0 ? (neg = 1, -(unsigned long long)v) : v; fmt_num(tmp, &len, u, 10, 0); s = tmp; break; }
        case 'u': { unsigned long long v = lng ? va_arg(ap, unsigned long long) : va_arg(ap, unsigned); fmt_num(tmp, &len, v, 10, 0); s = tmp; break; }
        case 'x': case 'X': { unsigned long long v = lng ? va_arg(ap, unsigned long long) : va_arg(ap, unsigned); fmt_num(tmp, &len, v, 16, *f == 'X'); s = tmp; break; }
        case 'c': { tmp[0] = va_arg(ap, int); len = 1; s = tmp; break; }
        case 's': { s = va_arg(ap, const char *); if (!s) s = "(null)"; len = strlen(s); break; }
        case '%': PUT('%'); continue;
        default: PUT('%'); PUT(*f); continue;
        }
        int pad = w - len - neg;
        if (neg && zero) PUT('-');
        if (!left) while (pad-- > 0) PUT(zero ? '0' : ' ');
        if (neg && !zero) PUT('-');
        for (int i = 0; i < len; i++) PUT(s[i]);
        if (left) while (pad-- > 0) PUT(' ');
    }
    if (n) buf[o < n ? o : n - 1] = 0;
    va_end(ap);
    return o;
}
