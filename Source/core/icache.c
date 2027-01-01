//(c) uARM project    https://github.com/uARM-Palm/uARM    uARM@dmitry.gr
/* CXCE direct mapped I-cache. Separate tag RAM allows invalidation with
 * one contiguous clear. No stored pointer into the evictable RAM cache. */
#include <string.h>
#include "icache.h"
#include "util.h"
#include "endian.h"
#define LINE 32u
#define SETS 2048u
#define VALID 1u
#define PRIV_ONLY 2u
struct icache {
    struct ArmMem *mem;
    struct ArmMmu *mmu;
    uint32_t tag[SETS];
    _Alignas(4) uint8_t data[SETS * LINE];
};
void icacheInval(struct icache *ic) { memset(ic->tag, 0, sizeof ic->tag); }
struct icache *icacheInit(struct ArmMem *mem, struct ArmMmu *mmu) {
    struct icache *ic = core_alloc(sizeof *ic);
    if (!ic)
        ERR("cannot alloc icache");
    ic->mem = mem;
    ic->mmu = mmu;
    icacheInval(ic);
    return ic;
}
void icacheInvalAddr(struct icache *ic, uint32_t va) {
    unsigned k = va / LINE % SETS;
    if ((ic->tag[k] & ~PRIV_ONLY) == ((va & ~(LINE - 1)) | VALID))
        ic->tag[k] = 0;
}
static __attribute__((noinline)) bool refill(struct icache *ic, uint32_t va, uint_fast8_t sz, bool priv,
                                             uint_fast8_t *fsr, void *buf) {
    uint8_t attr;
    uint32_t pa, base = va & ~(LINE - 1);
    if (!mmuTranslate(ic->mmu, base, priv, false, &pa, fsr, &attr))
        return false;
    if (!mmuIsOn(ic->mmu) || !(attr & MMU_MAPPING_CACHEABLE)) {
        if (memAccess(ic->mem, pa + (va & (LINE - 1)), sz, MEM_ACCESS_TYPE_READ, buf))
            return true;
    } else {
        unsigned k = va / LINE % SETS;
        ic->tag[k] = 0;
        if (memAccess(ic->mem, pa, LINE, MEM_ACCESS_TYPE_READ, ic->data + k * LINE)) {
            ic->tag[k] = base | VALID | (priv ? PRIV_ONLY : 0);
            memcpy(buf, ic->data + va % (LINE * SETS), sz);
            return true;
        }
    }
    if (fsr)
        *fsr = 13;
    return false;
}
bool icacheFetch(struct icache *ic, uint32_t va, uint_fast8_t sz, bool priv, uint_fast8_t *fsr,
                 void *buf) {
    if (va & (sz - 1)) {
        if (fsr)
            *fsr = 3;
        return false;
    }
    unsigned tag = ic->tag[va / LINE % SETS];
    if ((tag & ~(priv ? PRIV_ONLY : 0u)) != ((va & ~(LINE - 1)) | VALID))
        return refill(ic, va, sz, priv, fsr, buf);
    /* Both supported targets are little endian. */
    const uint8_t *p = ic->data + va % (LINE * SETS);
    if (sz == 4)
        *(uint32_t *)buf = *(const uint32_t *)p;
    else if (sz == 2)
        *(uint16_t *)buf = *(const uint16_t *)p;
    else
        memcpy(buf, p, sz);
    return true;
}
