/* Linux harness for cold boot, checkpoint creation and replay of the portable image */
static void write_file(const char *name, const void *data, size_t length) {
    FILE *f = fopen(name, "wb");
    if (!f || fwrite(data, 1, length, f) != length || fclose(f))
        fail("Write error");
}
static void run(int argc, char **argv) {
    if (argc < 2)
        fail("usage: vm boot RAM | vm advance | vm replay [ms] | vm tap [x y] | vm double x y | vm "
             "verify");
    int boot = !strcmp(argv[1], "boot"), tap = !strcmp(argv[1], "tap");
    int dbl = !strcmp(argv[1], "double");
    if (dbl && argc != 4)
        fail("double needs x y");
    int advance = !strcmp(argv[1], "advance");
    build_snapshot = advance || boot;
    if (boot) {
        if (argc != 3)
            fail("Need RAM file from pack.py raw");
        flat = malloc(SIZE);
        if (!flat)
            fail("malloc");
        meta = fopen(argv[2], "rb");
        consume(meta, flat, SIZE);
        fclose(meta);
        meta = NULL;
    } else {
        open_image();
        start_video();
        if (!strcmp(argv[1], "verify")) {
            for (unsigned i = 0; i < NPAGES; i++)
                get_page(i, 0);
            return;
        }
    }
    if (getenv("VM_RTC"))
        sim_raw = strtoul(getenv("VM_RTC"), NULL, 0);
    if (getenv("VM_OTG"))
        sim_otg = strtoul(getenv("VM_OTG"), NULL, 0);
    if (getenv("VM_LEVEL"))
        level = atoi(getenv("VM_LEVEL"));
    if (level > 100 || level < -1)
        fail("Invalid level");
    if (!boot && getenv("VM_RESUME"))
        restore_session();
    if (restore && !advance)
        budget = 5000;
    if (getenv("VM_BUDGET"))
        budget = strtoul(getenv("VM_BUDGET"), NULL, 0);
    if (budget < 1500 || budget > 10000)
        fail("bad budget");
    initialize();
    if ((tap || dbl) && argc == 4) {
        x = atoi(argv[2]);
        y = atoi(argv[3]);
        if (x < 0 || x > 319 || y < 0 || y > 239)
            fail("Tap out of range");
    }
    unsigned count = boot      ? 65000
                     : advance ? 18700
                     : dbl     ? 18000
                               : (tap         ? 2400
                                  : argc == 3 ? strtoul(argv[2], 0, 10)
                                              : 1000);
    for (unsigned i = 0; i < count; i++) {
        if (tap && (i == 10 || i == 90))
            set_pen(i == 10);
        if (dbl && (i == 10 || i == 65 || i == 150 || i == 205))
            set_pen(i == 10 || i == 150);
        millisecond();
    }
    if (boot || advance) {
        meta = fopen(advance ? "desktop.raw" : "snapshot.raw", "wb");
        memset(state, 0, sizeof state);
        cx_cpu(cpu, state, 0);
        state[63] = ticks * 10000;
        if (!meta || fwrite(state, 1, sizeof state, meta) != sizeof state ||
            fwrite(dev, 1, sizeof dev, meta) != sizeof dev)
            fail("Checkpoint write failed");
        for (unsigned k = 0; k < NPAGES; k++) {
            if (fwrite(ram_at(k * PAGE, 0), 1, PAGE, meta) != PAGE)
                fail("Short snapshot");
        }
        fclose(meta);
        meta = NULL;
    }
    if (getenv("VM_SAVE") && !checkpoint())
        fail("Save failed");
    fprintf(stderr,
            "slot=%d sequence=%u fallback=%d bytes=%u io=%u rtc_reads=%u battery_polls=%u "
            "status=%02x/%02x/%02x\n",
            last_slot, serial, rolled_back, save_bytes, io_count, rtc_reads, power_reads,
            *ram_at(0x3e03128, 0), *ram_at(0x3e03129, 0), *ram_at(0x3e0312a, 0));
    write_file("screen.rgb565", ram_at(FB, 0), 320 * 240 * 2);
    fprintf(stderr, "pc=%08x ticks=%u instructions=%u page_loads=%u dirty=%u\n", PC, ticks, executed,
            reads, writes);
}
static int finish(void) {
    if (problem)
        fprintf(stderr, "ERROR %s\n", problem);
    return !!problem;
}
