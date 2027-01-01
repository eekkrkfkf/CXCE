/* CXCE: restartable, verified checkpoints. Save only privately owned pages
 * and video. The underlying program image always remains read-only.
 * A/B files alternate, so the only known good checkpoint is never opened wb.
 * Nothing in a save is a native pointer. Integers use the target's LE order. */
#define SAVETAG 0x32534358u
#define DONE 0x454e4f44u
#define VIDEO_PAGES (FB_LEN / PAGE)
#define FIRST_FB (FB / PAGE)
#define MAX_WRITES 3072u
#define BUFFER 32768
static int mouse_x = 158, mouse_y = 112;
static int last_slot = -1, rolled_back;
static uint32_t serial;
static unsigned save_bytes;
static const char *names[2] = {"ResumeA.tns", "ResumeB.tns"};
struct Info {
    uint32_t tag, version, image, seq, count, ms, mx, my, px, py, down, sum;
};
static _Alignas(4) uint8_t stream[BUFFER];
static unsigned used, total, avail;
static uint32_t crc;
static void begin_io(void) {
    used = total = avail = 0;
    crc = 0;
}
static int flush_stream(void) {
    if (!used)
        return 1;
    if (image_write(stream, 1, used, meta) != used)
        return 0;
    crc = crc32(crc, stream, used);
    total += used;
    used = 0;
    return 1;
}
static int put_bytes(const void *ptr, unsigned len) {
    if (len > BUFFER || (used + len > BUFFER && !flush_stream()))
        return 0;
    memcpy(stream + used, ptr, len);
    used += len;
    return 1;
}
static int read_bytes(void *dest, unsigned len) {
    uint8_t *p = dest;
    while (len) {
        if (used == avail) {
            used = 0;
            avail = image_read(stream, 1, BUFFER, meta);
            if (!avail || avail > BUFFER)
                return 0;
        }
        unsigned n = avail - used;
        if (n > len)
            n = len;
        memcpy(p, stream + used, n);
        used += n;
        p += n;
        len -= n;
    }
    return 1;
}
static int header_ok(const struct Info *h) {
    return h->tag == SAVETAG && h->version == 2 && h->image == base_id && h->seq &&
           h->count >= VIDEO_PAGES && h->count <= MAX_WRITES + VIDEO_PAGES && h->mx < 320 &&
           h->my < 240 && h->px < 320 && h->py < 240 && h->down <= 1 &&
           crc32(0, (const Bytef *)h, sizeof(*h) - 4) == h->sum;
}
/* Return 0 on absence, -1 on invalid data. Check the entire CRC before
 * committing any state. No seek relative to EOF or filesystem rename needed. */
static int verify_slot(int slot, struct Info *h) {
    ImageFile *f = image_open(names[slot], "rb");
    if (!f)
        return 0;
    unsigned n = 0, pending = 0;
    uint32_t c = 0, tail[3];
    int good = 0;
    for (;;) {
        size_t got = image_read(stream + pending, 1, BUFFER - pending, f);
        if (got > BUFFER - pending)
            break;
        if (!got) {
            if (pending == sizeof tail && n >= sizeof(*h) + sizeof dev + sizeof state) {
                memcpy(tail, stream, sizeof tail);
                good = tail[0] == DONE && tail[1] == n && tail[2] == c;
            }
            break;
        }
        pending += got;
        if (!n) {
            if (pending < sizeof *h)
                break;
            memcpy(h, stream, sizeof *h);
            if (!header_ok(h))
                break;
        }
        if (pending > sizeof tail) {
            unsigned take = pending - sizeof tail;
            c = crc32(c, stream, take);
            n += take;
            if (n > sizeof(*h) + sizeof dev + sizeof state + (PAGE + 4) * h->count)
                break;
            memmove(stream, stream + take, sizeof tail);
            pending = sizeof tail;
        }
    }
    image_close(f);
    if (good)
        save_bytes = n + sizeof tail;
    return good ? 1 : -1;
}
static int write_slot(const struct Info *h) {
    uint32_t regs[64] = {0};
    cx_cpu(cpu, regs, 0);
    if (!put_bytes(h, sizeof *h) || !put_bytes(regs, sizeof regs) || !put_bytes(dev, sizeof dev))
        return 0;
    unsigned count = 0;
    for (unsigned i = 0; i < NPAGES; i++) {
        if (!dirty[i])
            continue;
        unsigned k = encode_page(page[i], block);
        uint32_t rec = i | (k << 16);
        if (!put_bytes(&rec, 4) || !put_bytes(k ? block : page[i], k ? k : PAGE))
            return 0;
        count++;
    }
    if (count != h->count || !flush_stream())
        return 0;
    uint32_t tail[3] = {DONE, total, crc};
    return image_write(tail, 1, sizeof tail, meta) == sizeof tail;
}
static int checkpoint(void) {
    int s = last_slot == 0 ? 1 : 0;
    struct Info h = {SAVETAG, 2, base_id, serial + 1, writes + VIDEO_PAGES, ticks, mouse_x, mouse_y,
                     x,       y, pen,     0},
                check;
    if (!h.seq)
        h.seq = 1;
    h.sum = crc32(0, (const Bytef *)&h, sizeof(h) - 4);
    if (!header_ok(&h))
        return 0;
    meta = image_open(names[s], "wb");
    if (!meta)
        return 0;
    begin_io();
    int ok = write_slot(&h);
    int closed = image_close(meta);
    meta = NULL;
    if (!ok || closed != 0 || verify_slot(s, &check) != 1 || memcmp(&check, &h, sizeof h))
        return 0;
    serial = h.seq;
    last_slot = s;
    return 1;
}
static void restore_session(void) {
    struct Info h[2], file_header;
    int found[2] = {0, 0};
    for (int i = 0; i < 2; i++) {
        ImageFile *f = image_open(names[i], "rb");
        if (!f)
            continue;
        found[i] = image_read(&h[i], 1, sizeof h[i], f) == sizeof h[i] && header_ok(h + i) ? 1 : -1;
        image_close(f);
    }
    if (!found[0] && !found[1])
        return;
    int s = found[1] == 1 && (found[0] != 1 || (int32_t)(h[1].seq - h[0].seq) > 0);
    if (found[s] != 1 || verify_slot(s, h + s) != 1) {
        s ^= 1;
        if (found[s] != 1 || verify_slot(s, h + s) != 1)
            fail("Save damaged or wrong image. Back up ResumeA/B and move them out of CXCE.");
        rolled_back = 1;
    }
    if (found[1 - s] < 0)
        rolled_back = 1;
    meta = image_open(names[s], "rb");
    begin_io();
    if (!meta || !read_bytes(&file_header, sizeof file_header) ||
        memcmp(&file_header, h + s, sizeof file_header) || !read_bytes(state, sizeof state) ||
        !read_bytes(dev, sizeof dev))
        fail("Save read error");
    unsigned prev = 0, seen = 0;
    for (unsigned j = 0; j < h[s].count; j++) {
        uint32_t rec;
        if (!read_bytes(&rec, 4))
            fail("Save index error");
        unsigned i = rec & 0xffff, len = rec >> 16;
        if (i >= NPAGES || (j && i <= prev) || len >= PAGE)
            fail("Invalid saved page");
        prev = i;
        uint8_t *p;
        if (i - FIRST_FB < VIDEO_PAGES) {
            p = page[i];
            seen++;
        } else {
            if (writes >= MAX_WRITES || dirty[i])
                fail("Too many saved pages");
            p = alloc_page();
            if (!p)
                fail("Not enough RAM to resume. Restart CX II.");
            page[i] = p;
            dirty[i] = 1;
            writes++;
        }
        if (len) {
            if (!read_bytes(block, len) || !decode_page(block, len, p))
                fail("Save decode error");
        } else if (!read_bytes(p, PAGE))
            fail("Save truncated");
    }
    if (seen != VIDEO_PAGES)
        fail("Saved LCD data missing");
    image_close(meta);
    meta = NULL;
    mouse_x = h[s].mx;
    mouse_y = h[s].my;
    x = h[s].px;
    y = h[s].py;
    pen = h[s].down;
    last_slot = s;
    serial = h[s].seq;
    ticks = h[s].ms;
    restore = 1;
}
