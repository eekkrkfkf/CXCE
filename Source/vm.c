/* CXCE - GPLv3 */
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include "core/CPU.h"
static struct ArmCpu *cpu;
static unsigned cycles, ticks, executed;
#define PC cpuGetRegExternal(cpu, 15)
#define BASE 0x30000000u
#define SIZE 0x4000000u
#ifdef _TINSPIRE
#include <libndls.h>
#endif
#include <setjmp.h>
static jmp_buf escape;
static const char *problem;
_Noreturn void fail(const char *message) {
    problem = message;
    longjmp(escape, 1);
}
static void *allocs[8];
static int nalloc;
void *core_alloc(size_t n) {
    if (nalloc == 8)
        fail("CPU allocator limit");
    return allocs[nalloc++] = malloc(n);
}
/* Sparse board model. Unimplemented peripherals only retain low register bits. */
static unsigned dev[32][256];
#define REG(a) dev[((a) >> 24) & 31][((a) >> 2) & 255]
#define IRQ(n) REG(0x4a000000 + (n))
#define TM(n) REG(0x51000000 + (n))
static int irq;
static int pen, x = 22, y = 227;
extern void cx_cpu(struct ArmCpu *, uint32_t *, int);
static uint32_t state[64];
#include "pages.h"
void *cx_ram_ptr(uint32_t off, int write) { return ram_at(off, write); }
#include "board.h"
#include "session.h"
static unsigned budget = 10000;

static void update(void) {
    unsigned p = IRQ(0) & ~IRQ(8);
    if (p && !IRQ(16)) {
        IRQ(16) = p & -p;
        IRQ(20) = __builtin_ctz(p);
    }
    if (irq != !!IRQ(16)) {
        irq = !irq;
        cpuIrq(cpu, false, irq);
    }
}
static bool bus(void *ctx, uint32_t addr, uint_fast8_t n, bool wr, void *b) {
    unsigned off = addr - BASE;
    if (off < SIZE && n <= SIZE - off) {
        if ((off & (PAGE - 1)) + n > PAGE) {
            unsigned k = PAGE - (off & (PAGE - 1));
            return bus(ctx, addr, k, wr, b) && bus(ctx, addr + k, n - k, wr, (uint8_t *)b + k);
        }
        uint8_t *p = ram_at(off, wr);
        if (n == 4 && !(off & 3)) {
            if (wr)
                memcpy(p, b, 4);
            else
                memcpy(b, p, 4);
        } else if (wr)
            memcpy(p, b, n);
        else
            memcpy(b, p, n);
        return true;
    }
    if (addr >= 0x34000000 && addr < 0x40000000) {
        if (!wr)
            memset(b, 0, n);
        return true;
    }
    unsigned a = addr & ~3u, v = 0, *r = &REG(a);
    if (n > 4) {
        memset(b, 0, n);
        return true;
    }
    if (wr)
        memcpy(&v, b, n);
    if (wr) {
        switch (a) {
        case 0x50000020:
        case 0x50004020:
        case 0x50008020:
#ifndef _TINSPIRE
            putchar(v & 255);
#endif
            break;
        case 0x4a000000:
        case 0x4a000010:
        case 0x4a000018:
            *r &= ~v;
            update();
            break;
        case 0x4a000008:
            *r = v;
            update();
            break;
        default:
            *r = v;
            break;
        }
    } else {
#ifndef _TINSPIRE
        if (build_snapshot) {
            /* Fixed power-on values used only when building the stock image. */
            if (a == 0x57000070)
                v = 0x24;
            else if (a == 0x57000064 || a == 0x57000068 || a == 0x5700006c)
                v = 1;
            else
                v = *r;
        } else
#endif
            if (a >= 0x57000070 && a <= 0x57000088)
            v = rtc_data(a & 255);
        else if (a == 0x500ffff0)
            v = battery_reg(addr);
        else
            v = *r;
        switch (a) {
        case 0x50000010:
        case 0x50004010:
        case 0x50008010:
            v = 6;
            break;
        case 0x4e000010:
            v = 1;
            break;
        case 0x4e00000c:
            v = 0xffffffff;
            break;
        case 0x59000024:
            v = 1;
            break;
        case 0x59000034:
            v = 0xff;
            break;
        case 0x58000000:
            v = (v & ~1u) | 0x8000;
            break;
        /* DeviceEmulator touch driver uses inverted ADC0 (Y) and ADC1 (X). */
        case 0x58000010:
            v = (pen ? 0 : 0x8000) | (85 + (x * 880 + 440) / 320);
            break;
        case 0x5800000c:
            v = (pen ? 0 : 0x8000) | (918 - (y * 875 + 437) / 240);
            break;
        /* Report ready on the IIS DMA channel. No audio is processed. */
        case 0x4b000094:
            v = 0x100400;
            break;
        case 0x55000000:
            v |= 0x80;
            break;
        case 0x560000b0:
            v = 0x32410000;
            break;
        case 0x51000040:
            v = TM(60) ? TM(60) - (cycles % budget) * TM(60) / budget : 0;
            break;
        }
        memcpy(b, &v, n);
    }
    return true;
}
static void set_pen(int down) {
    if (pen == down)
        return;
    pen = down;
    IRQ(24) |= 512;
    IRQ(0) |= 1u << 31;
    update();
}
static void initialize(void) {
    struct ArmMem *m = memInit();
    if (!memRegionAdd(m, 0, 0xffffffff, bus, NULL))
        fail("Bus setup failed");
    cpu = cpuInit(0x30075b60, m, false, false, -1, 0x41129200, 0x0d172172);
    if (restore) {
        cx_cpu(cpu, state, 1);
        irq = !!state[50];
        if (last_slot < 0)
            ticks = state[63] / 10000;
        if (pen)
            set_pen(0);
    }
}
/* Independent scheduler, RTC reads use real seconds. Avoid burning host CPU
 * in the idle loop for this specific CE build. Never skip a pending IRQ. */
static void millisecond(void) {
    if (!(ticks % 10) && (TM(8) & 0x10000)) {
        IRQ(0) |= 1u << 13;
        update();
    }
    if (!(ticks % 23) && (REG(0x4b0000a0) & 2) && (REG(0x55000000) & 1)) {
        IRQ(0) |= 1u << 19;
        update();
    }
    if (TM(8) & 0x100000) {
        IRQ(0) |= 1u << 14;
        update();
    }
    unsigned count = 0;
    for (cycles = 0; cycles < budget; cycles++) {
        if (!(cycles & 31) && PC == 0x80077e14 && !irq && !*ram_at(0x26969f8, 0)) {
            cycles = budget - 1;
        }
        cpuCycle(cpu);
        count++;
    }
    executed += count;
    ticks++;
}
#ifdef _TINSPIRE
#include "device.h"
#else
#include "host.h"
#endif
int main(int argc, char **argv) {
    if (!setjmp(escape))
        run(argc, argv);
    cleanup_pages();
    for (int i = 0; i < nalloc; i++)
        free(allocs[i]);
    return finish();
}
