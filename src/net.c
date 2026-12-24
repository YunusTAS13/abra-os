// ABRA OS - PCI, e1000 ag surucusu, ARP/IPv4/ICMP/UDP, DHCP istemcisi, DNS istemcisi
#include "kdefs.h"

// ---------- port G/Ç ----------
static inline void outl(uint16_t p, uint32_t v) { asm volatile("outl %0,%1" ::"a"(v), "Nd"(p)); }
static inline uint32_t inl(uint16_t p) { uint32_t v; asm volatile("inl %1,%0" : "=a"(v) : "Nd"(p)); return v; }

// ---------- PCI yapılandırma alanı ----------
static uint32_t pci_addr(int bus, int dev, int fn, int off) {
    return 0x80000000u | ((uint32_t)bus << 16) | ((uint32_t)dev << 11) | ((uint32_t)fn << 8) | ((uint32_t)off & 0xFC);
}
uint32_t pci_read32(int bus, int dev, int fn, int off) { outl(0xCF8, pci_addr(bus, dev, fn, off)); return inl(0xCFC); }
void pci_write32(int bus, int dev, int fn, int off, uint32_t v) { outl(0xCF8, pci_addr(bus, dev, fn, off)); outl(0xCFC, v); }
int pci_find(uint16_t vendor, uint16_t device, int *ob, int *od, int *of) {
    for (int b = 0; b < 8; b++) for (int d = 0; d < 32; d++) {
        for (int f = 0; f < 8; f++) {
            uint32_t id = pci_read32(b, d, f, 0);
            if ((id & 0xFFFF) == 0xFFFF) break;
            if ((id & 0xFFFF) == vendor && (id >> 16) == device) { *ob = b; *od = d; *of = f; return 1; }
            uint32_t h = pci_read32(b, d, f, 0x0C);
            if (!((h >> 16) & 0x80)) break;
        }
    }
    return 0;
}
void pci_enable(int bus, int dev, int fn, uint32_t bits) {
    uint32_t cmd = pci_read32(bus, dev, fn, 4);
    pci_write32(bus, dev, fn, 4, (cmd & 0xFFFF0000u) | ((cmd & 0xFFFFu) | bits));
}

// ---------- yardımcılar ----------
#define IP4(a,b,c,d) ((uint32_t)(a) | ((uint32_t)(b)<<8) | ((uint32_t)(c)<<16) | ((uint32_t)(d)<<24))
static void put_ip(uint8_t *p, uint32_t ip) { p[0] = ip; p[1] = ip >> 8; p[2] = ip >> 16; p[3] = ip >> 24; }
static uint32_t get_ip(const uint8_t *p) { return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }
static uint16_t rd16be(const uint8_t *p) { return (uint16_t)((p[0] << 8) | p[1]); }
static uint32_t rd32be(const uint8_t *p) { return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3]; }
static void wr16be(uint8_t *p, uint16_t v) { p[0] = v >> 8; p[1] = v; }
static void wr32be(uint8_t *p, uint32_t v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; }
static uint32_t sum_be(const uint8_t *p, int len, uint32_t s) {
    while (len > 1) { s += ((uint32_t)p[0] << 8) | p[1]; p += 2; len -= 2; }
    if (len) s += (uint32_t)p[0] << 8;
    return s;
}
static uint16_t csum_fin(uint32_t s) { while (s >> 16) s = (s & 0xFFFF) + (s >> 16); return (uint16_t)~s; }
static uint16_t csum(const uint8_t *p, int len) { return csum_fin(sum_be(p, len, 0)); }
static uint16_t l4_csum(uint32_t src, uint32_t dst, int proto, const uint8_t *d, int len) {
    uint8_t ph[12]; put_ip(ph, src); put_ip(ph + 4, dst); ph[8] = 0; ph[9] = proto; wr16be(ph + 10, len);
    return csum_fin(sum_be(ph, 12, sum_be(d, len, 0)));
}
static void ip_str(uint32_t ip, char *o) { ksnprintf(o, 20, "%u.%u.%u.%u", ip & 255, (ip >> 8) & 255, (ip >> 16) & 255, (ip >> 24) & 255); }

// ---------- e1000 ----------
uint8_t my_mac[6];
int net_err;
#define E_CTRL 0x0000
#define E_STATUS 0x0008
#define E_EERD 0x0014
#define E_ICR 0x00C0
#define E_IMC 0x00D0
#define E_RCTL 0x0100
#define E_TCTL 0x0400
#define E_TIPG 0x0410
#define E_RDBAL 0x2800
#define E_RDBAH 0x2804
#define E_RDLEN 0x2808
#define E_RDH 0x2810
#define E_RDT 0x2818
#define E_TDBAL 0x3800
#define E_TDBAH 0x3804
#define E_TDLEN 0x3808
#define E_TDH 0x3810
#define E_TDT 0x3818
#define E_RAL 0x5400
#define E_RAH 0x5404
typedef struct __attribute__((packed)) { uint64_t addr; uint16_t len; uint8_t cso, cmd, status, css; uint16_t special; } TxD;
typedef struct __attribute__((packed)) { uint64_t addr; uint16_t len, csum; uint8_t status, errors; uint16_t special; } RxD;
#define NTX 32
#define NRX 64
#define RXBUF_SZ 2048
static volatile uint8_t *mmio;
static TxD *txr; static uint8_t *txbuf; static int tx_cur;
static RxD *rxr; static uint8_t *rxbuf; static int rx_cur;
static uint32_t dev_id;
static int link_ok;
static uint32_t erd(int o) { return *(volatile uint32_t *)(mmio + o); }
static void ewr(int o, uint32_t v) { *(volatile uint32_t *)(mmio + o) = v; asm volatile("" ::: "memory"); }

static int e1000_send(const void *data, int len) {
    if (!mmio || len < 14 || len > 1514) return -1;
    TxD *d = &txr[tx_cur];
    for (int t = 0; t < 2000000 && !(d->status & 1); t++) asm volatile("pause");
    if (!(d->status & 1)) return -1;
    uint8_t *b = txbuf + (size_t)tx_cur * 1536;
    memcpy(b, data, len);
    asm volatile("" ::: "memory");
    d->addr = (uint64_t)(uintptr_t)b; d->len = len; d->cso = 0; d->cmd = 0x0B; d->status = 0; d->css = 0; d->special = 0;
    asm volatile("" ::: "memory");
    tx_cur = (tx_cur + 1) % NTX;
    ewr(E_TDT, tx_cur);
    for (int t = 0; t < 2000000; t++) { if (d->status & 1) return 0; asm volatile("pause"); }
    return -1;
}
static int e1000_recv(uint8_t *out, int max) {
    RxD *d = &rxr[rx_cur];
    if (!(d->status & 1)) return 0;
    asm volatile("" ::: "memory");
    int len = d->len;
    if (d->errors) len = 0;
    if (len > max) len = max;
    if (len > 0 && (d->status & 2)) memcpy(out, (void *)(uintptr_t)d->addr, len); else len = 0;
    d->status = 0;
    asm volatile("" ::: "memory");
    int old = rx_cur; rx_cur = (rx_cur + 1) % NRX;
    ewr(E_RDT, old);
    return len;
}
static int e1000_init(void) {
    static const uint16_t ids[] = {0x100E, 0x100F, 0x1004, 0x10D3, 0x10EA, 0x15A2, 0x15B8, 0x15D7, 0x15D8, 0x0D4E, 0x15E3, 0};
    int bus = 0, dev = 0, fn = 0, found = 0;
    for (int i = 0; ids[i]; i++) if (pci_find(0x8086, ids[i], &bus, &dev, &fn)) { found = 1; break; }
    if (!found) { net_err = -1; return 0; }
    dev_id = ids[0];
    for (int i = 0; ids[i]; i++) { int b2, d2, f2; if (pci_find(0x8086, ids[i], &b2, &d2, &f2) && b2 == bus && d2 == dev && f2 == fn) { dev_id = ids[i]; break; } }
    pci_enable(bus, dev, fn, 0x6);                    // bellek + bus master
    uint32_t bar = pci_read32(bus, dev, fn, 0x10);
    uint32_t pa = bar & ~0xFu;
    if (!pa || (bar & 1)) { net_err = -2; return 0; }
    mmio = (volatile uint8_t *)(uintptr_t)pa;
    ewr(E_IMC, 0xFFFFFFFFu); (void)erd(E_ICR);
    uint32_t c = erd(E_CTRL);
    ewr(E_CTRL, c | (1u << 26));
    for (uint64_t t = plat_ms(); plat_ms() - t < 10; ) asm volatile("pause");
    ewr(E_IMC, 0xFFFFFFFFu); (void)erd(E_ICR);
    ewr(E_CTRL, erd(E_CTRL) | (1u << 6) | (1u << 5));  // SLU + ASDE
    for (int i = 0; i < 128; i++) ewr(0x5200 + i * 4, 0);
    uint32_t ral = erd(E_RAL), rah = erd(E_RAH);
    if (!(rah & 0x80000000u) || (ral == 0 && (rah & 0xFFFF) == 0)) {
        uint32_t lo = 0, hi = 0;
        for (int i = 0; i < 3; i++) {
            ewr(E_EERD, 1u | ((uint32_t)i << 2));
            uint32_t v = 0; int t = 0;
            do { v = erd(E_EERD); } while (!(v & 0x10) && ++t < 200000);
            uint32_t w = v >> 16;
            if (i == 0) lo |= w; else if (i == 1) { lo |= w << 16; } else hi = w;
        }
        ral = lo; rah = hi;
    }
    for (int i = 0; i < 6; i++) my_mac[i] = i < 4 ? (uint8_t)(ral >> (i * 8)) : (uint8_t)(rah >> ((i - 4) * 8));
    ewr(E_RAL, ((uint32_t)my_mac[0]) | ((uint32_t)my_mac[1] << 8) | ((uint32_t)my_mac[2] << 16) | ((uint32_t)my_mac[3] << 24));
    ewr(E_RAH, (1u << 31) | my_mac[4] | ((uint32_t)my_mac[5] << 8));
    // TX halka
    txr = kcalloc(NTX * sizeof(TxD)); txbuf = kcalloc(NTX * 1536);
    if (!txr || !txbuf) { net_err = -3; return 0; }
    for (int i = 0; i < NTX; i++) txr[i].status = 1;
    ewr(E_TDBAL, (uint32_t)(uintptr_t)txr); ewr(E_TDBAH, (uint32_t)((uint64_t)(uintptr_t)txr >> 32));
    ewr(E_TDLEN, NTX * 16); ewr(E_TDH, 0); ewr(E_TDT, 0);
    ewr(E_TIPG, 0x0060200A); ewr(E_TCTL, 0x0004010A);
    // RX halka
    rxr = kcalloc(NRX * sizeof(RxD)); rxbuf = kcalloc(NRX * RXBUF_SZ);
    if (!rxr || !rxbuf) { net_err = -3; return 0; }
    for (int i = 0; i < NRX; i++) rxr[i].addr = (uint64_t)(uintptr_t)(rxbuf + (size_t)i * RXBUF_SZ);
    rx_cur = 0;
    ewr(E_RDBAL, (uint32_t)(uintptr_t)rxr); ewr(E_RDBAH, (uint32_t)((uint64_t)(uintptr_t)rxr >> 32));
    ewr(E_RDLEN, NRX * 16); ewr(E_RDH, 0); ewr(E_RDT, NRX - 1);
    ewr(E_RCTL, 0x0400801A);                          // EN|UPE|MPE|BAM|SECRC, 2048 bayt
    link_ok = (erd(E_STATUS) & 2) ? 1 : 0;
    return 1;
}
static const char *e1000_name(void) {
    switch (dev_id) {
    case 0x100E: return "Intel 82540EM (e1000)";
    case 0x100F: return "Intel 82545EM (e1000)";
    case 0x1004: return "Intel 82543GC (e1000)";
    case 0x10D3: return "Intel 82574L (e1000e)";
    case 0x10EA: return "Intel 82577LM (e1000e)";
    case 0x15B8: return "Intel 82579LM (e1000e)";
    default: return "Intel e1000 uyumlu";
    }
}

// ---------- ağ durumu ----------
static int net_up;
static uint32_t my_ip, my_mask, my_gw, my_dns;
static int net_dhcp;
static uint32_t rx_pkts, tx_pkts, ip_id;
static uint16_t my_rand = 0x1234;

static int eth_send(const uint8_t *dst, uint16_t type, const void *payload, int len) {
    uint8_t fr[1514]; if (len > 1500) return -1;
    memcpy(fr, dst, 6); memcpy(fr + 6, my_mac, 6); fr[12] = type >> 8; fr[13] = type & 255;
    memcpy(fr + 14, payload, len);
    int n = 14 + len; if (n < 60) { memset(fr + n, 0, 60 - n); n = 60; }
    int r = e1000_send(fr, n);
    if (!r) tx_pkts++;
    return r;
}

// ---------- ARP ----------
typedef struct { uint32_t ip; uint8_t mac[6]; int used; } ArpE;
static ArpE arp[16]; static int arp_next;
static void arp_add(uint32_t ip, const uint8_t *mac) {
    if (!ip || ip == 0xFFFFFFFFu) return;
    for (int i = 0; i < 16; i++) if (arp[i].used && arp[i].ip == ip) { memcpy(arp[i].mac, mac, 6); return; }
    ArpE *e = &arp[arp_next]; arp_next = (arp_next + 1) % 16;
    e->ip = ip; memcpy(e->mac, mac, 6); e->used = 1;
}
static int arp_lookup(uint32_t ip, uint8_t *mac) {
    for (int i = 0; i < 16; i++) if (arp[i].used && arp[i].ip == ip) { memcpy(mac, arp[i].mac, 6); return 1; }
    return 0;
}
static void handle_arp(const uint8_t *p, int n) {
    if (n < 28 || rd16be(p) != 1 || rd16be(p + 2) != 0x0800 || p[4] != 6 || p[5] != 4) return;
    uint32_t spa = get_ip(p + 14), tpa = get_ip(p + 24);
    arp_add(spa, p + 8);
    if (rd16be(p + 6) == 1 && tpa == my_ip) {
        uint8_t a[28]; wr16be(a, 1); wr16be(a + 2, 0x0800); a[4] = 6; a[5] = 4; wr16be(a + 6, 2);
        memcpy(a + 8, my_mac, 6); put_ip(a + 14, my_ip); memcpy(a + 18, p + 8, 6); put_ip(a + 24, spa);
        eth_send(p + 8, 0x0806, a, 28);
    }
}
static int ip_send_mac(uint32_t dst, const uint8_t *dmac, uint8_t proto, const void *payload, int len);
static int arp_resolve(uint32_t ip, uint8_t *mac, int timeout_ms) {
    if (arp_lookup(ip, mac)) return 1;
    uint8_t a[28]; wr16be(a, 1); wr16be(a + 2, 0x0800); a[4] = 6; a[5] = 4; wr16be(a + 6, 1);
    memcpy(a + 8, my_mac, 6); put_ip(a + 14, my_ip); memset(a + 18, 0, 6); put_ip(a + 24, ip);
    uint8_t bc[6]; memset(bc, 0xFF, 6);
    eth_send(bc, 0x0806, a, 28);
    uint64_t t0 = plat_ms();
    while (plat_ms() - t0 < (uint64_t)timeout_ms) {
        net_poll();
        if (arp_lookup(ip, mac)) return 1;
        asm volatile("pause");
    }
    return arp_lookup(ip, mac);
}

// ---------- IPv4 + UDP ----------
static int ip_send_mac(uint32_t dst, const uint8_t *dmac, uint8_t proto, const void *payload, int len) {
    uint8_t pkt[1500]; if (len > 1480) return -1;
    pkt[0] = 0x45; pkt[1] = 0; wr16be(pkt + 2, (uint16_t)(20 + len)); wr16be(pkt + 4, (uint16_t)ip_id++); wr16be(pkt + 6, 0x4000);
    pkt[8] = 64; pkt[9] = proto; wr16be(pkt + 10, 0);
    put_ip(pkt + 12, my_ip); put_ip(pkt + 16, dst);
    wr16be(pkt + 10, csum(pkt, 20));
    if (len > 0) memcpy(pkt + 20, payload, len);
    return eth_send(dmac, 0x0800, pkt, 20 + len);
}
static int ip_send_ex(uint32_t dst, uint8_t proto, const void *payload, int len, int bcast) {
    uint8_t dmac[6];
    if (bcast || dst == 0xFFFFFFFFu) { memset(dmac, 0xFF, 6); return ip_send_mac(dst, dmac, proto, payload, len); }
    uint32_t nh = (dst & my_mask) == (my_ip & my_mask) ? dst : my_gw;
    if (!arp_resolve(nh, dmac, 600)) return -1;
    return ip_send_mac(dst, dmac, proto, payload, len);
}
static int ip_send(uint32_t dst, uint8_t proto, const void *payload, int len) { return ip_send_ex(dst, proto, payload, len, 0); }
static int udp_send(uint32_t dst, uint16_t sport, uint16_t dport, const void *data, int len, int bcast) {
    uint8_t b[1480]; if (len > 1472) return -1;
    wr16be(b, sport); wr16be(b + 2, dport); wr16be(b + 4, (uint16_t)(8 + len)); wr16be(b + 6, 0);
    if (len > 0) memcpy(b + 8, data, len);
    uint16_t c = l4_csum(my_ip, dst, 17, b, 8 + len); if (!c) c = 0xFFFF; wr16be(b + 6, c);
    return ip_send_ex(dst, 17, b, 8 + len, bcast);
}

// ---------- ICMP / ping ----------
static int ping_id = 0xAB12, ping_seq, ping_active, ping_got, ping_wait, ping_fin;
static int ping_count, ping_sent, ping_recv, ping_rtt, ping_ttl, ping_need_send;
static uint32_t ping_dst; static uint64_t ping_t0; static char ping_host[64];
static char pq[8][110]; static int pqh, pqt;
static void pq_push(const char *s) { if (pqt - pqh >= 8) return; strncpy_s(pq[pqt & 7], s, 110); pqt++; }
static void ping_send_now(void) {
    uint8_t pkt[40]; memset(pkt, 0, sizeof pkt);
    ping_seq++; pkt[0] = 8; pkt[1] = 0; pkt[4] = ping_id >> 8; pkt[5] = ping_id; pkt[6] = ping_seq >> 8; pkt[7] = ping_seq;
    for (int i = 8; i < 40; i++) pkt[i] = (uint8_t)(i + ping_seq);
    wr16be(pkt + 2, csum(pkt, 40));
    ping_wait = 1; ping_got = 0; ping_t0 = plat_ms();
    ip_send(ping_dst, 1, pkt, 40);
    ping_sent++;
}
static void handle_icmp(uint32_t src, uint32_t dst, const uint8_t *p, int n, int ttl) {
    (void)dst;
    if (n < 8) return;
    if (p[0] == 8 && csum(p, n) == 0) {                 // bize gelen echo istegi -> yanitla
        if (n > 1480) return;
        uint8_t r[1480]; memcpy(r, p, n); r[0] = 0; wr16be(r + 2, 0); wr16be(r + 2, csum(r, n));
        uint8_t mac[6]; if (arp_lookup(src, mac)) ip_send_mac(src, mac, 1, r, n);
    } else if (p[0] == 0 && ping_wait && src == ping_dst && n >= 8) {
        if (rd16be(p + 4) == ping_id && rd16be(p + 6) == ping_seq) {
            ping_rtt = (int)(plat_ms() - ping_t0); ping_got = 1; ping_ttl = ttl;
        }
    }
}

// ---------- DNS ----------
static int dns_wait, dns_ok, dns_fail; static uint16_t dns_id; static uint32_t dns_res;
static void dns_skip_name(const uint8_t *p, int n, int *o) {
    int i = *o, guard = 0;
    while (i < n && guard++ < 128) {
        int l = p[i];
        if (l == 0) { i++; break; }
        if ((l & 0xC0) == 0xC0) { i += 2; break; }
        i += l + 1;
    }
    *o = i;
}
static void dns_input(const uint8_t *p, int n) {
    if (!dns_wait || n < 12) return;
    if (rd16be(p) != dns_id) return;
    uint16_t fl = rd16be(p + 2);
    if (!(fl & 0x8000)) return;
    dns_wait = 0;
    if ((fl & 15) != 0) { dns_fail = 1; return; }
    int qd = rd16be(p + 4), an = rd16be(p + 6), o = 12;
    for (int i = 0; i < qd && o < n; i++) { dns_skip_name(p, n, &o); o += 4; }
    for (int i = 0; i < an && o + 10 <= n; i++) {
        dns_skip_name(p, n, &o);
        if (o + 10 > n) break;
        uint16_t ty = rd16be(p + o), cl = rd16be(p + o + 2), rl = rd16be(p + o + 8);
        o += 10;
        if (o + rl > n) break;
        if (ty == 1 && cl == 1 && rl == 4) { dns_res = get_ip(p + o); dns_ok = 1; return; }
        o += rl;
    }
    dns_fail = 1;
}
static int parse_ip(const char *s, uint32_t *out) {
    uint32_t ip = 0; int part = 0, v = 0, dig = 0;
    for (;; s++) {
        if (*s >= '0' && *s <= '9') { v = v * 10 + (*s - '0'); dig = 1; if (v > 255) return 0; }
        else if (*s == '.' || *s == 0) {
            if (!dig || part >= 4) return 0;
            ip |= (uint32_t)v << (part * 8); part++; v = 0; dig = 0;
            if (*s == 0) break;
        } else return 0;
    }
    if (part != 4) return 0;
    *out = ip; return 1;
}
static int dns_query_to(uint32_t srv, const uint8_t *q, int qlen, uint16_t sp, int timeout_ms) {
    dns_wait = 1; dns_ok = dns_fail = 0;
    if (udp_send(srv, sp, 53, q, qlen, 0) < 0) { dns_wait = 0; return 0; }
    uint64_t t0 = plat_ms();
    while (dns_wait && plat_ms() - t0 < (uint64_t)timeout_ms) { net_poll(); asm volatile("pause"); }
    dns_wait = 0;
    return dns_ok;
}
static int dns_resolve(const char *name, uint32_t *out, int timeout_ms) {
    uint8_t q[300]; int o = 12;
    static uint16_t qid = 0x2200;
    qid += 7; dns_id = qid;
    memset(q, 0, 12); wr16be(q, dns_id); wr16be(q + 2, 0x0100); wr16be(q + 4, 1);
    const char *s = name; int ll = 0, lp = o++;          // uzunluk baytının yeri; veri lp+1'den baslar
    while (*s) {
        if (*s == '.') { if (!ll || ll > 63) return 0; q[lp] = ll; ll = 0; lp = o++; }
        else { if (o >= 290) return 0; q[o++] = (uint8_t)*s; ll++; }
        s++;
    }
    if (!ll) return 0;
    q[lp] = ll;
    q[o++] = 0; wr16be(q + o, 1); wr16be(q + o + 2, 1); o += 4;
    uint16_t sp = 0xC000 | (qid & 0x3FFF);
    if (dns_query_to(my_dns, q, o, sp, timeout_ms > 900 ? 900 : timeout_ms)) { *out = dns_res; return 1; }
    if (my_gw && my_gw != my_dns && dns_query_to(my_gw, q, o, sp, timeout_ms > 900 ? 900 : timeout_ms)) { *out = dns_res; return 1; }
    return 0;
}

// ---------- DHCP ----------
static int dhcp_state, dhcp_done; static uint32_t dhcp_xid, dhcp_server, dhcp_offer, dhcp_mask, dhcp_gw, dhcp_dns;
static void dhcp_send(int msg, uint32_t req_ip, uint32_t srv) {
    uint8_t p[340]; memset(p, 0, sizeof p);
    p[0] = 1; p[1] = 1; p[2] = 6; wr32be(p + 4, dhcp_xid); wr16be(p + 8, 0); wr16be(p + 10, 0x8000);
    memcpy(p + 28, my_mac, 6); p[236] = 0x63; p[237] = 0x82; p[238] = 0x53; p[239] = 0x63;
    int o = 240;
    p[o++] = 53; p[o++] = 1; p[o++] = msg;
    if (msg == 3) { p[o++] = 50; p[o++] = 4; put_ip(p + o, req_ip); o += 4; p[o++] = 54; p[o++] = 4; put_ip(p + o, srv); o += 4; }
    p[o++] = 55; p[o++] = 3; p[o++] = 1; p[o++] = 3; p[o++] = 6;
    p[o++] = 255;
    udp_send(0xFFFFFFFFu, 68, 67, p, 300, 1);
}
static void dhcp_input(const uint8_t *p, int n) {
    if (n < 240 || p[0] != 2 || rd32be(p + 4) != dhcp_xid || memcmp(p + 236, "\x63\x82\x53\x63", 4)) return;
    uint32_t yi = get_ip(p + 16), mask = 0, gw = 0, dns = 0, srv = get_ip(p + 20);
    int msg = 0;
    for (int o = 240; o < n;) {
        int c = p[o++]; if (c == 0) continue; if (c == 255) break; if (o >= n) break;
        int l = p[o++]; if (o + l > n) break;
        if (c == 53 && l == 1) msg = p[o];
        else if (c == 1 && l == 4) mask = get_ip(p + o);
        else if (c == 3 && l >= 4) gw = get_ip(p + o);
        else if (c == 6 && l >= 4) dns = get_ip(p + o);
        else if (c == 54 && l == 4) srv = get_ip(p + o);
        o += l;
    }
    if (msg == 2 && dhcp_state == 0) {                 // OFFER
        dhcp_offer = yi; dhcp_mask = mask; dhcp_gw = gw; dhcp_dns = dns; dhcp_server = srv ? srv : get_ip(p + 20);
        dhcp_state = 1; dhcp_send(3, dhcp_offer, dhcp_server);
    } else if (msg == 5 && dhcp_state == 1) {         // ACK
        if (yi) {
            my_ip = yi; my_mask = mask ? mask : IP4(255, 255, 255, 0); my_gw = gw; my_dns = dns ? dns : my_gw;
            dhcp_state = 2; dhcp_done = 1; net_dhcp = 1;
        } else { dhcp_state = 0; }
    }
}
static int dhcp_run(int timeout_ms) {
    uint64_t t0 = plat_ms(), last = 0;
    dhcp_xid = ((uint32_t)plat_ms() << 8) ^ 0x5A17C0DEu ^ ((uint32_t)my_mac[3] << 16) ^ ((uint32_t)my_mac[5] << 24);
    dhcp_state = 0; dhcp_done = 0; my_ip = 0;
    dhcp_send(1, 0, 0); last = t0;
    while (!dhcp_done && plat_ms() - t0 < (uint64_t)timeout_ms) {
        net_poll();
        if (!dhcp_done && plat_ms() - last > 700) { last = plat_ms(); dhcp_send(dhcp_state == 1 ? 3 : 1, dhcp_offer, dhcp_server); }
        asm volatile("pause");
    }
    return dhcp_done;
}

// ---------- gelen paketler ----------
static void handle_udp(const uint8_t *p, int n) {
    if (n < 8) return;
    uint16_t sp = rd16be(p), dp = rd16be(p + 2), l = rd16be(p + 4);
    if (l < 8 || l > n) return;
    if (dp == 68 && my_ip == 0) dhcp_input(p + 8, l - 8);
    else if (sp == 53) dns_input(p + 8, l - 8);
}
static void handle_ip(const uint8_t *smac, const uint8_t *p, int n) {
    if (n < 20 || (p[0] >> 4) != 4) return;
    int ihl = (p[0] & 15) * 4; if (ihl < 20 || ihl > n) return;
    int tot = rd16be(p + 2); if (tot < ihl) return; if (tot > n) tot = n;
    uint32_t src = get_ip(p + 12), dst = get_ip(p + 16);
    if (src) arp_add(src, smac);
    if (dst != my_ip && dst != 0xFFFFFFFFu) return;
    const uint8_t *pl = p + ihl; int plen = tot - ihl;
    if (p[9] == 1) handle_icmp(src, dst, pl, plen, p[8]);
    else if (p[9] == 17) handle_udp(pl, plen);
}
void net_poll(void) {
    if (!net_up) return;
    uint8_t pkt[1600];
    for (int k = 0; k < 32; k++) {
        int n = e1000_recv(pkt, sizeof pkt);
        if (n <= 0) break;
        if (n < 14) continue;
        rx_pkts++;
        uint16_t type = (uint16_t)((pkt[12] << 8) | pkt[13]);
        if (type == 0x0806) handle_arp(pkt + 14, n - 14);
        else if (type == 0x0800) handle_ip(pkt + 6, pkt + 14, n - 14);
        else continue;
        if (rx_pkts & 15) { /* devam */ }
    }
}
void net_tick(void) { link_ok = net_up && (erd(E_STATUS) & 2) ? 1 : 0; net_poll(); }

// ---------- genel API ----------
void net_init(void) {
    net_err = 0;
    my_rand = (uint16_t)(plat_ms() >> 3);
    if (!e1000_init()) { net_up = 0; return; }
    my_ip = IP4(10, 0, 2, 15); my_mask = IP4(255, 255, 255, 0); my_gw = IP4(10, 0, 2, 2); my_dns = IP4(10, 0, 2, 3);
    net_up = 1;
    plat_idle();
    if (dhcp_run(2500)) { /* DHCP basarili */ }
    else { my_ip = IP4(10, 0, 2, 15); my_mask = IP4(255, 255, 255, 0); my_gw = IP4(10, 0, 2, 2); my_dns = IP4(10, 0, 2, 3); }
}
int net_ready(void) { return net_up; }
void net_cfg(char *buf, int n) {
    char ip[20], mk[20], gw[20], dns[20], mac[24];
    if (!net_up) { ksnprintf(buf, n, "Ağ: bağdaştırıcı bulunamadı"); return; }
    ip_str(my_ip, ip); ip_str(my_mask, mk); ip_str(my_gw, gw); ip_str(my_dns, dns);
    ksnprintf(mac, sizeof mac, "%02x:%02x:%02x:%02x:%02x:%02x", my_mac[0], my_mac[1], my_mac[2], my_mac[3], my_mac[4], my_mac[5]);
    ksnprintf(buf, n, "Ağ     : %s (%s)\nMAC    : %s\nIP     : %s/%s (%s)\nAğ geçidi: %s\nDNS    : %s\nPaket  : RX %u / TX %u\n",
              e1000_name(), link_ok ? "bağlantı var" : "kablo yok", mac, ip, mk, net_dhcp ? "DHCP" : "statik", gw, dns, rx_pkts, tx_pkts);
}
int net_ping_start(const char *host, int count) {
    if (!net_up) return -3;
    if (count < 1) count = 4; if (count > 20) count = 20;
    uint32_t dst;
    strncpy_s(ping_host, host, sizeof ping_host);
    if (!parse_ip(host, &dst)) {
        if (!dns_resolve(host, &dst, 3000)) return -2;
    }
    ping_dst = dst; ping_count = count; ping_sent = ping_recv = 0; ping_seq = 0; ping_got = 0; ping_wait = 0; ping_fin = 0;
    ping_active = 1; ping_need_send = 1; pqh = pqt = 0;
    char ip[20], l[110]; ip_str(ping_dst, ip);
    ksnprintf(l, sizeof l, "PING %s (%s): 40 bayt veri", ping_host, ip); pq_push(l);
    return 0;
}
int net_ping_busy(void) { return ping_active; }
// 1 = satir hazir, 0 = beklemede, -1 = bitti
int net_ping_step(char *out, int n) {
    if (!ping_active) return -1;
    if (pqh < pqt) { strncpy_s(out, pq[pqh & 7], n); pqh++; return 1; }
    if (ping_fin) { ping_active = 0; return -1; }
    if (ping_need_send) { ping_need_send = 0; ping_send_now(); return 0; }
    net_poll();
    if (ping_wait) {
        char l[110], ip[20]; ip_str(ping_dst, ip);
        if (ping_got) {
            ping_wait = 0; ping_recv++;
            ksnprintf(l, sizeof l, "40 bayt %s: ICMP yanıt #%d, %d ms, TTL=%d", ip, ping_seq, ping_rtt, ping_ttl); pq_push(l);
        } else if (plat_ms() - ping_t0 >= 1000) {
            ping_wait = 0; ksnprintf(l, sizeof l, "İstek #%d zaman aşımına uğradı.", ping_seq); pq_push(l);
        }
        if (!ping_wait) {
            if (ping_sent >= ping_count) {
                char ip2[20]; ip_str(ping_dst, ip2);
                ksnprintf(l, sizeof l, "--- %s ping istatistikleri ---", ping_host); pq_push(l);
                ksnprintf(l, sizeof l, "%d paket gönderildi, %d alındı, %%%d kayıp", ping_sent, ping_recv, ping_sent ? (ping_sent - ping_recv) * 100 / ping_sent : 0); pq_push(l);
                ping_fin = 1;
            } else ping_need_send = 1;
        }
    }
    if (pqh < pqt) { strncpy_s(out, pq[pqh & 7], n); pqh++; return 1; }
    if (ping_fin) { ping_active = 0; return -1; }
    return 0;
}
