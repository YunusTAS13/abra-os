#include "kdefs.h"

FsFile g_files[FS_MAX];
static int fs_valid_name(const char *n) {
    return n && n[0] && strlen(n) < sizeof(g_files[0].name);
}
FsFile *fs_find(const char *n) {
    if (!fs_valid_name(n)) return 0;
    for (int i = 0; i < FS_MAX; i++) if (g_files[i].used && !strcmp(g_files[i].name, n)) return &g_files[i];
    return 0;
}
FsFile *fs_create(const char *n) {
    if (!fs_valid_name(n)) return 0;
    FsFile *f = fs_find(n); if (f) return f;
    for (int i = 0; i < FS_MAX; i++) if (!g_files[i].used) { memset(&g_files[i], 0, sizeof(FsFile)); strncpy_s(g_files[i].name, n, 32); g_files[i].used = true; return &g_files[i]; }
    return 0;
}
int fs_write(const char *n, const void *d, uint32_t len) {
    if (!fs_valid_name(n) || len == UINT32_MAX || (len && !d)) return -1;
    FsFile *f = fs_create(n); if (!f) return -1;
    if (len + 1 > f->cap) {
        uint8_t *nb = kmalloc((size_t)len + 1);
        if (!nb) { if (!f->data) memset(f, 0, sizeof *f); return -1; }
        if (len) memcpy(nb, d, len);
        kfree(f->data); f->data = nb; f->cap = len + 1;
    } else if (len) memmove(f->data, d, len);
    f->data[len] = 0; f->size = len; return 0;
}
int fs_delete(const char *n) { FsFile *f = fs_find(n); if (!f) return -1; kfree(f->data); memset(f, 0, sizeof *f); return 0; }
void fs_init(void) {
    const char *r = "ABRA OS'a hoş geldiniz!\n\nBu dosya RAM diskte durur; kapatınca silinir.\nNot Defteri'nde Ctrl+S ile kaydedebilirsiniz.\nTerminal için 'yardim' yazın.\n";
    fs_write("OKU.TXT", r, strlen(r));
    const char *h = "HELLO WORLD!\n"; fs_write("HELLO.TXT", h, strlen(h));
}
