/* CXCE: single-board ARM926 host optimization. Never cache a host pointer:
 * the underlying compressed-RAM slot can be evicted on any miss.
 * A valid entry describes exactly 1 KiB, no bigger than the ARM subpage.
 * Access kind and privilege are checked independently. */
struct FastMap {
    uint32_t tag, off;
};
extern struct FastMap fast_map[256];
void fast_flush(void);
void *cx_ram_ptr(uint32_t off, int write);
static inline bool quick_data(uint32_t vaddr, bool priv, bool wr, void *buf, unsigned sz) {
    unsigned index = (vaddr >> 10 ^ vaddr >> 18) & 255;
    uint32_t tag = (vaddr & ~1023u) | (priv ? 4 : 0) | (wr ? 2 : 1);
    struct FastMap *e = &fast_map[index];
    if ((e->tag & (~3u | (wr ? 2u : 1u))) != tag)
        return false;
    void *p = cx_ram_ptr(e->off + (vaddr & 1023u), wr);
    if (sz == 4) {
        if (wr)
            memcpy(p, buf, 4);
        else
            memcpy(buf, p, 4);
    } else if (sz == 1) {
        if (wr)
            *(uint8_t *)p = *(uint8_t *)buf;
        else
            *(uint8_t *)buf = *(uint8_t *)p;
    } else if (sz == 2) {
        if (wr)
            memcpy(p, buf, 2);
        else
            memcpy(buf, p, 2);
    } else {
        if (wr)
            memcpy(p, buf, sz);
        else
            memcpy(buf, p, sz);
    }
    return true;
}
static inline void quick_remember(uint32_t va, uint32_t pa, bool priv, bool wr) {
    if (pa - 0x30000000u >= 0x4000000u)
        return;
    struct FastMap *e = &fast_map[(va >> 10 ^ va >> 18) & 255];
    uint32_t off = (pa - 0x30000000u) & ~1023u;
    uint32_t tag = (va & ~1023u) | (priv ? 4 : 0);
    if ((e->tag & ~3u) != tag || e->off != off) {
        e->tag = tag;
        e->off = off;
    }
    e->tag |= wr ? 2 : 1;
}
