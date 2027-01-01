/* CXCE 0.2 board I/O. All physical CX II registers are read only.
 * No TI OS offsets, ADC requests or charger control. */
#define EPOCH_2000 946684800u
#define EPOCH_2020 1577836800u
#define EPOCH_2100 4102444800u
#define ZONE 28800u
struct Date {
    unsigned y, m, d, h, mi, s, w;
};
static int powered, level = -1;
static unsigned otg_raw, rtc_reads, power_reads;
static int time_ok, anchored;
static uint32_t anchor_raw, anchor_local;
#ifndef _TINSPIRE
static int build_snapshot;
static uint32_t sim_raw = 1798288997u; /* fixed source for deterministic replay */
static uint32_t sim_otg = 0x300000;
#endif
static uint32_t start_rtc;
static uint32_t raw_clock(void) {
#ifdef _TINSPIRE
    return *(volatile uint32_t *)0x90090000;
#else
    return sim_raw;
#endif
}
static unsigned days_in(unsigned y, unsigned m) {
    static const uint8_t lens[] = {0, 31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    return lens[m] + (m == 2 && !(y % 4)); /* 2000..2099 */
}
static uint32_t date_seconds(struct Date t) {
    if (t.y < 2000 || t.y >= 2100 || !t.m || t.m > 12 || !t.d || t.d > days_in(t.y, t.m) || t.h > 23 ||
        t.mi > 59 || t.s > 59)
        return 0;
    unsigned days = t.d - 1;
    for (unsigned y = 2000; y < t.y; y++)
        days += 365 + !(y % 4);
    for (unsigned m = 1; m < t.m; m++)
        days += days_in(t.y, m);
    return EPOCH_2000 + days * 86400 + t.h * 3600 + t.mi * 60 + t.s;
}
static struct Date as_date(uint32_t seconds) {
    struct Date t = {2000, 1, 1, 0, 0, 0, 0};
    if (seconds < EPOCH_2000 || seconds >= EPOCH_2100)
        seconds = EPOCH_2000;
    t.s = seconds % 60;
    t.mi = seconds / 60 % 60;
    t.h = seconds / 3600 % 24;
    t.w = (seconds / 86400 + 4) % 7;
    unsigned days = (seconds - EPOCH_2000) / 86400;
    while (days >= 365 + !(t.y % 4)) {
        days -= 365 + !(t.y % 4);
        t.y++;
    }
    while (days >= days_in(t.y, t.m)) {
        days -= days_in(t.y, t.m);
        t.m++;
    }
    t.d = days + 1;
    return t;
}
static uint32_t wall_time(void) {
    uint32_t raw = raw_clock();
    time_ok = 1;
    if (anchored && raw >= anchor_raw && raw - anchor_raw < EPOCH_2100 - anchor_local)
        return anchor_local + (raw - anchor_raw);
    if (raw >= EPOCH_2020 && raw < EPOCH_2100 - ZONE)
        return raw + ZONE;
    time_ok = 0;
    /* Still count hardware seconds until the user supplies a calendar. */
    return EPOCH_2000 + (raw % 86400);
}
static unsigned bcd(unsigned v) { return (v / 10) * 16 + v % 10; }
static unsigned rtc_data(unsigned offset) {
    struct Date t = as_date(wall_time());
    switch (offset) {
    case 0x70:
        rtc_reads++;
        return bcd(t.s);
    case 0x74:
        return bcd(t.mi);
    case 0x78:
        return bcd(t.h);
    case 0x7c:
        return bcd(t.d);
    case 0x80:
        return t.w + 1;
    case 0x84:
        return bcd(t.m);
    case 0x88:
        return bcd(t.y - 2000);
    default:
        return 0;
    }
}
static void sample_usb(void) {
#ifdef _TINSPIRE
    otg_raw = *(volatile uint32_t *)0xb0000080; /* CX II top FOTG210 OTGCSR */
#else
    otg_raw = sim_otg;
#endif
    /* B-device with B-session valid or valid VBUS. An A-host may itself
     * supply VBUS and must not be treated as external power. */
    powered = otg_raw != 0xffffffffu && !!(otg_raw & (1u << 21)) &&
              !!(otg_raw & ((1u << 17) | (1u << 19))) && !(otg_raw & (1u << 16));
}
static unsigned battery_reg(unsigned addr) {
    if (addr == 0x500ffff0) {
        sample_usb();
        power_reads++;
#ifdef _TINSPIRE
        /* The captured status bar is not a continuous fuel gauge. */
        if (raw_clock() - start_rtc >= 900)
            level = -1;
#endif
        return !powered;
    }
    if (addr == 0x500ffff1)
        return level < 0 ? 0 : 100 - level;
    return 0;
}
/* DeviceEmulator's battdrvr.dll accepts 0..100 only, and synthesizes a
 * voltage. Translate its status stores to CE UNKNOWN if the gauge isn't
 * available. Never alter the ROM or claim to measure a voltage. */
void cx_status_store(uint32_t pc, void *buf, unsigned size) {
#ifndef _TINSPIRE
    if (build_snapshot)
        return;
#endif
    if (size == 1 && level < 0 && (pc == 0xc09112cc || pc == 0xc09112dc))
        *(uint8_t *)buf = 0xff;
    if (size == 4 && pc == 0xc0911334)
        memset(buf, 0, 4);
}
