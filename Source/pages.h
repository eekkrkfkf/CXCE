/* CXCE - page-backed 64 MiB virtual SDRAM, GPL-3.0-only.
 * Use only a small cache for clean pages. Dirty pages are never evicted.
 * The LCD scanout is permanently resident and kept separate from the cursor. */
#include <zlib.h>
/* Ndless exposes the native stream API. Avoid the extra newlib FILE pool
 * and cap the active image handles. Keep host stdio for tests. */
#ifdef _TINSPIRE
typedef NUC_FILE ImageFile;
#define image_open nuc_fopen
#define image_read nuc_fread
#define image_seek nuc_fseek
#define image_close nuc_fclose
#define image_write nuc_fwrite
#else
typedef FILE ImageFile;
#define image_open fopen
#define image_read fread
#define image_seek fseek
#define image_close fclose
#define image_write fwrite
#endif
#define PAGE 8192u
#define NPAGES (SIZE / PAGE)
#define CACHE 1024
#include "fast.h"
#define FAST 0x80000000u
#define AHEAD 65536u
#define BANKS 24
#define FB 0x3f00000u
#define FB_LEN (19 * PAGE)
static uint32_t map[NPAGES][2];
static uint8_t *page[NPAGES], dirty[NPAGES], *slots[CACHE];
static unsigned victim[CACHE], hand, reads, writes;
static _Alignas(4) uint8_t block[PAGE + 128], zeros[PAGE];
static unsigned base_id, io_count, video_changed = 1;
static unsigned short slot_id[NPAGES];
/* LRU read-ahead in aligned 64 KiB banks. Each is optional. Keep the
 * compressed hot part small and never evict the only copy of a write. */
struct Bank {
    uint8_t *data;
    unsigned addr, size, age;
};
static struct Bank bank[BANKS];
static unsigned nbanks = 1, usage;
static _Alignas(4) uint8_t primary[AHEAD];
static uint8_t *alloc_page(void) {
    uint8_t *p = malloc(PAGE);
    while (!p && nbanks > 1) {
        free(bank[--nbanks].data);
        memset(&bank[nbanks], 0, sizeof(struct Bank));
        p = malloc(PAGE);
    }
    return p;
}
static const uint8_t *fast_record(ImageFile *f, uint32_t addr, unsigned len) {
    unsigned done = 0;
    while (done < len) {
        uint32_t key = addr & ~(AHEAD - 1);
        unsigned off = addr & (AHEAD - 1);
        unsigned n = len - done;
        if (n > AHEAD - off)
            n = AHEAD - off;
        struct Bank *v = bank;
        for (unsigned j = 0; j < nbanks; j++) {
            if (bank[j].size && key == bank[j].addr) {
                v = bank + j;
                break;
            }
            if (bank[j].age < v->age)
                v = bank + j;
        }
        if (!v->size || v->addr != key) {
            if (!bank[0].data)
                bank[0].data = primary;
            else if (nbanks < BANKS) {
                uint8_t *p = malloc(AHEAD);
                if (p) {
                    v = bank + nbanks++;
                    v->data = p;
                }
            }
            if (image_seek(f, (long)(key & 0xffffff), SEEK_SET))
                fail("Image seek failed");
            v->size = image_read(v->data, 1, AHEAD, f);
            v->addr = key;
            io_count++;
        }
        v->age = ++usage;
        if (v->size < off + n || v->size > AHEAD)
            fail("Incomplete fast page");
        if (n == len)
            return v->data + off;
        memcpy(block + done, v->data + off, n);
        addr += n;
        done += n;
    }
    return block;
}
static _Alignas(4) uint16_t screen[FB_LEN / 2];
static ImageFile *parts[9], *meta;
static int restore;
#ifndef _TINSPIRE
static unsigned char *flat;
#endif
static void consume(ImageFile *f, void *p, size_t n) {
    if (!f || image_read(p, 1, n, f) != n)
        fail("File missing or truncated. Copy all files together.");
}
static unsigned part_use[9], part_count;
static ImageFile *get_part(unsigned id) {
    part_use[id] = ++usage;
    if (!parts[id]) {
        if (part_count == 3) {
            unsigned old = 9;
            for (unsigned i = 0; i < 9; i++)
                if (parts[i] && (old == 9 || part_use[i] < part_use[old]))
                    old = i;
            if (old == 9)
                fail("Image file table error");
            image_close(parts[old]);
            parts[old] = NULL;
            part_count--;
        }
        char name[] = "Data0.tns";
        name[4] += id;
        parts[id] = image_open(name, "rb");
        if (!parts[id])
            fail("Missing Data file. Copy the entire CXCE folder.");
        part_count++;
    }
    return parts[id];
}
static void open_image(void) {
    uint32_t hdr[6];
    meta = image_open("State.tns", "rb");
    consume(meta, hdr, sizeof hdr);
    if (memcmp(hdr, "CXCEv1\0", 8) || hdr[2] > 1 || !hdr[3] || hdr[3] > 9 ||
        hdr[4] != sizeof state + sizeof dev + sizeof map)
        fail("Bad State.tns");
    restore = hdr[2];
    consume(meta, state, sizeof state);
    consume(meta, dev, sizeof dev);
    consume(meta, map, sizeof map);
    image_close(meta);
    meta = NULL;
    uLong sum = crc32(0, (const Bytef *)state, sizeof state);
    sum = crc32(sum, (const Bytef *)dev, sizeof dev);
    sum = crc32(sum, (const Bytef *)map, sizeof map);
    base_id = sum;
    if (sum != hdr[5])
        fail("State.tns checksum error");
    for (unsigned i = hdr[3]; i; i--)
        get_part(i - 1);
    for (unsigned i = 0; i < NPAGES; i++) {
        if (map[i][0] >> 24 >= hdr[3] || (map[i][1] & ~FAST) > sizeof block ||
            ((map[i][1] & FAST) && ((map[i][1] & ~FAST) < 5 || (map[i][1] & ~FAST) > PAGE + 4)))
            fail("Invalid page table");
    }
}
static void fetch_page(unsigned i, uint8_t *dest) {
    uint32_t a = map[i][0], len = map[i][1];
    if (!len) {
        memset(dest, 0, PAGE);
        return;
    }
    ImageFile *f = get_part(a >> 24);
#ifdef PROFILE_PAGES
    static unsigned char seen[NPAGES];
    if (!seen[i]) {
        fprintf(stderr, "page %u\n", i);
        seen[i] = 1;
    }
#endif
    if (len & FAST) {
        len &= ~FAST;
        const uint8_t *q = fast_record(f, a, len);
        uint32_t sum;
        memcpy(&sum, q, 4);
        if (len == PAGE + 4)
            memcpy(dest, q + 4, PAGE);
        else if (!decode_page(q + 4, len - 4, dest))
            fail("Bad page encoding");
        if (adler32(1, dest, PAGE) != sum)
            fail("Bad page checksum");
        reads++;
        return;
    }
    io_count++;
    if (image_seek(f, (long)(a & 0xffffff), SEEK_SET))
        fail("Image seek failed");
    consume(f, block, len);
    uLongf size = PAGE;
    if (uncompress(dest, &size, block, len) != Z_OK || size != PAGE)
        fail("Bad page. Copy matching State and Data files.");
    reads++;
}
static void start_video(void) {
    for (unsigned off = 0; off < FB_LEN; off += PAGE) {
        unsigned i = (off + FB) / PAGE;
        page[i] = (uint8_t *)screen + off;
        dirty[i] = 1;
        fetch_page(i, page[i]);
    }
}
static uint8_t *get_page(unsigned i, int write) {
    uint8_t *old = page[i], *p;
    if (write && !dirty[i]) {
        if (writes >= 3072)
            fail("24 MiB write limit. Exit and reopen WinCE.");
        /* Transfer ownership of a cached page without copying or aliasing it. */
        if (old && old != zeros) {
            slots[slot_id[i]] = NULL;
            dirty[i] = 1;
            writes++;
            return old;
        }
        p = alloc_page();
        if (!p)
            fail("Not enough RAM. Restart the calculator.");
        page[i] = p;
        dirty[i] = 1;
        writes++;
        if (old)
            memcpy(p, old, PAGE);
        else
            fetch_page(i, p);
    } else if (!old) {
        if (!map[i][1])
            return page[i] = zeros;
        unsigned k = hand++ % CACHE;
        p = slots[k];
        if (p) {
            unsigned prev = victim[k];
            if (page[prev] == p)
                page[prev] = NULL;
        } else {
            p = slots[k] = alloc_page();
            if (!p)
                fail("Not enough cache RAM");
        }
        slot_id[i] = k;
        victim[k] = i;
        fetch_page(i, p);
        page[i] = p;
    }
    return page[i];
}
static inline uint8_t *ram_at(unsigned off, int wr) {
#ifndef _TINSPIRE
    if (flat)
        return flat + off;
#endif
    if (wr && off - FB < FB_LEN)
        video_changed = 1;
    unsigned i = off / PAGE;
    uint8_t *p = page[i];
    if (!p || (wr && !dirty[i]))
        p = get_page(i, wr);
    return p + (off & (PAGE - 1));
}
static void cleanup_pages(void) {
    if (meta)
        image_close(meta);
    for (unsigned i = 1; i < nbanks; i++)
        free(bank[i].data);
    for (int i = 0; i < 9; i++)
        if (parts[i])
            image_close(parts[i]);
    for (int i = 0; i < CACHE; i++)
        free(slots[i]);
    for (unsigned i = 0; i < NPAGES; i++)
        if (dirty[i] && (i < FB / PAGE || i >= (FB + FB_LEN) / PAGE))
            free(page[i]);
#ifndef _TINSPIRE
    free(flat);
#endif
}
