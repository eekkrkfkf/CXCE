/* CXCE 0.2. Word-aligned page codec. A group has 32 little-endian flags,
 * followed by 32 literals (4 bytes) or matches (11-bit distance, 5-bit
 * length less 2). No dictionaries or references survive a page boundary. */
#define WORDS (PAGE / 4)
static unsigned short dictionary[2048];
static unsigned encode_page(const uint8_t *src, uint8_t *dst) {
    const uint32_t *w = (const uint32_t *)src;
    unsigned i = 0, k = 0;
    memset(dictionary, 0, sizeof dictionary);
    while (i < WORDS) {
        unsigned mask = 0, base = k;
        k += 4;
        for (unsigned j = 0; j < 32 && i < WORDS; j++) {
            if (k + 4 >= PAGE)
                return 0;
            unsigned h = (w[i] * 2654435761u) >> 21, prev = dictionary[h];
            dictionary[h] = i;
            if (i > prev && i + 1 < WORDS && w[prev] == w[i] && w[prev + 1] == w[i + 1]) {
                unsigned n = 2;
                while (n < 33 && i + n < WORDS && w[prev + n] == w[i + n])
                    n++;
                unsigned tok = ((n - 2) << 11) | (i - prev);
                dst[k++] = tok;
                dst[k++] = tok >> 8;
                mask |= 1u << j;
                i += n;
            } else {
                memcpy(dst + k, w + i, 4);
                k += 4;
                i++;
            }
        }
        memcpy(dst + base, &mask, 4);
    }
    return k;
}
static int decode_page(const uint8_t *src, unsigned len, uint8_t *dest) {
    unsigned i = 0, k = 0;
    uint32_t *w = (uint32_t *)dest;
    while (i < WORDS) {
        uint32_t mask;
        if (k + 4 > len)
            return 0;
        memcpy(&mask, src + k, 4);
        k += 4;
        for (unsigned j = 0; j < 32 && i < WORDS; j++, mask >>= 1) {
            if (mask & 1) {
                if (k + 2 > len)
                    return 0;
                unsigned tok = src[k] | (src[k + 1] << 8), d = tok & 2047, n = (tok >> 11) + 2;
                k += 2;
                if (!d || d > i || n > WORDS - i)
                    return 0;
                unsigned a = i - d;
                while (n--)
                    w[i++] = w[a++];
            } else {
                if (k + 4 > len)
                    return 0;
                memcpy(w + i, src + k, 4);
                k += 4;
                i++;
            }
        }
    }
    return k == len;
}
