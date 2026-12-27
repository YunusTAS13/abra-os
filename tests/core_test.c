#include "../src/kdefs.h"

/* Return the failing source line to make failures visible to the test runner. */
#define CHECK(expr) do { if (!(expr)) return __LINE__; } while (0)
static _Alignas(16) unsigned char arena[4096];

int main(void) {
    heap_init(arena, 0);
    CHECK(!kmalloc(1));
    heap_init(arena + 1, sizeof arena - 1);
    size_t initial = heap_free_bytes();
    CHECK(initial > 3000);
    CHECK(!kmalloc(SIZE_MAX));
    void *a = kmalloc(31), *b = kmalloc(100);
    CHECK(a && b && !((uintptr_t)a & 15));
    kfree(a); kfree(b);
    CHECK(heap_free_bytes() == initial);

    const uint32_t points[] = { 0x41, 0x131, 0x20AC, 0x1F600, 0x10FFFF };
    for (size_t i = 0; i < sizeof points / sizeof points[0]; i++) {
        char bytes[5] = {0};
        int n = utf8_encode(points[i], bytes);
        const char *p = bytes;
        CHECK(utf8_decode(&p) == (int)points[i]);
        CHECK(p == bytes + n);
    }
    const char *bad = "\xC0\xAF";
    CHECK(utf8_decode(&bad) == '?');
    const char *short_seq = "\xE2";
    CHECK(utf8_decode(&short_seq) == '?');
    char replacement[5] = {0};
    CHECK(utf8_encode(0x110000, replacement) == 1 && replacement[0] == '?');

    fs_init();
    CHECK(!fs_create("") && !fs_create("12345678901234567890123456789012"));
    CHECK(fs_write("TEST", "abc", 3) == 0);
    FsFile *f = fs_find("TEST");
    CHECK(f && f->size == 3);
    CHECK(fs_write("TEST", f->data + 1, 2) == 0);
    CHECK(f->size == 2 && !memcmp(f->data, "bc", 3));
    CHECK(fs_write("TEST", 0, UINT32_MAX) == -1);
    CHECK(f->size == 2);
    CHECK(fs_delete("TEST") == 0 && !fs_find("TEST"));
    return 0;
}
