/* GPL-3.0-only. Host UI, separate from the guest LCD. */
#define KEY(k) isKeyPressed(KEY_NSPIRE_##k)
static uint16_t panel[320 * 240];
static const uint8_t glyphs[][5] = {
    {62, 81, 73, 69, 62},  {0, 66, 127, 64, 0},   {98, 81, 73, 73, 70},  {34, 65, 73, 73, 54},
    {24, 20, 18, 127, 16}, {39, 69, 69, 69, 57},  {62, 73, 73, 73, 50},  {1, 113, 9, 5, 3},
    {54, 73, 73, 73, 54},  {38, 73, 73, 73, 62},  {126, 9, 9, 9, 126},   {127, 73, 73, 73, 54},
    {62, 65, 65, 65, 34},  {127, 65, 65, 34, 28}, {127, 73, 73, 73, 65}, {127, 9, 9, 9, 1},
    {62, 65, 73, 73, 122}, {127, 8, 8, 8, 127},   {0, 65, 127, 65, 0},   {32, 64, 65, 63, 1},
    {127, 8, 20, 34, 65},  {127, 64, 64, 64, 64}, {127, 2, 12, 2, 127},  {127, 4, 8, 16, 127},
    {62, 65, 65, 65, 62},  {127, 9, 9, 9, 6},     {62, 65, 81, 33, 94},  {127, 9, 25, 41, 70},
    {38, 73, 73, 73, 50},  {1, 1, 127, 1, 1},     {63, 64, 64, 64, 63},  {31, 32, 64, 32, 31},
    {63, 64, 56, 64, 63},  {99, 20, 8, 20, 99},   {7, 8, 112, 8, 7},     {97, 81, 73, 69, 67},
    {0, 0, 54, 0, 0},      {8, 8, 8, 8, 8},       {64, 32, 16, 8, 4},    {0, 64, 0, 0, 0},
    {8, 8, 62, 8, 8},      {99, 19, 8, 100, 99},  {64, 64, 64, 64, 64}};
#define PAPER 0xffff
#define GOLD 0xfe89
#define AQUA 0x4fdc
#define DARK 0x08e4
static void fillbox(int left, int top, int width, int height, uint16_t color) {
    for (int j = top; j < top + height; j++)
        for (int i = left; i < left + width; i++)
            panel[320 * j + i] = color;
}
static void text_at(int left, int top, const char *s, uint16_t c) {
    const char *special = ":-/.+%_";
    for (; *s && left <= 310; s++, left += 12) {
        int k = *s - '0';
        if (*s >= 'A' && *s <= 'Z')
            k = *s - 'A' + 10;
        else if (*s < '0' || *s > '9') {
            const char *a = strchr(special, *s);
            if (!a)
                continue;
            k = 36 + (a - special);
        }
        for (int i = 0; i < 5; i++)
            for (int j = 0; j < 7; j++)
                if (glyphs[k][i] & (1 << j))
                    fillbox(left + 2 * i, top + 2 * j, 2, 2, c);
    }
}
static void heading(const char *s) {
    fillbox(0, 0, 320, 240, DARK);
    fillbox(0, 0, 320, 36, 0x12ab);
    text_at(12, 11, s, PAPER);
}
static void publish(void) {
    lcd_blit(panel, SCR_320x240_565);
    video_changed = 1;
}
static void digits(char *p, unsigned n, unsigned len) {
    while (len) {
        p[--len] = '0' + n % 10;
        n /= 10;
    }
}
static void date_line(char *p, struct Date d) {
    digits(p, d.y, 4);
    digits(p + 5, d.m, 2);
    digits(p + 8, d.d, 2);
    digits(p + 11, d.h, 2);
    digits(p + 14, d.mi, 2);
    digits(p + 17, d.s, 2);
}
static void read_reference(void) {
    uint32_t data[4];
    ImageFile *f = image_open("ClockRef.tns", "rb");
    if (!f)
        return;
    int ok = image_read(data, 1, sizeof data, f) == sizeof data;
    image_close(f);
    if (ok && data[0] == 0x324b4c43 && crc32(0, (const Bytef *)data, 12) == data[3] &&
        data[2] >= EPOCH_2000 && data[2] < EPOCH_2100 && raw_clock() >= data[1]) {
        anchor_raw = data[1];
        anchor_local = data[2];
        anchored = 1;
    }
}
static int write_reference(uint32_t local) {
    uint32_t data[] = {0x324b4c43, raw_clock(), local, 0};
    data[3] = crc32(0, (const Bytef *)data, 12);
    ImageFile *f = image_open("ClockRef.tns", "wb");
    if (!f)
        return 0;
    int ok = image_write(data, 1, sizeof data, f) == sizeof data;
    int n = image_close(f);
    if (!ok || n)
        return 0;
    anchored = 0;
    read_reference();
    return anchored && anchor_local == local && anchor_raw == data[1];
}
static int digit_key(void) {
    if (KEY(0))
        return 0;
    if (KEY(1))
        return 1;
    if (KEY(2))
        return 2;
    if (KEY(3))
        return 3;
    if (KEY(4))
        return 4;
    if (KEY(5))
        return 5;
    if (KEY(6))
        return 6;
    if (KEY(7))
        return 7;
    if (KEY(8))
        return 8;
    if (KEY(9))
        return 9;
    return -1;
}
static unsigned parse_n(const char *s, int n) {
    unsigned v = 0;
    while (n--)
        v = v * 10 + *s++ - '0';
    return v;
}
static void adjust_clock(void) {
    char input[] = "____-__-__ __:__:__";
    static const unsigned char pos[] = {0, 1, 2, 3, 5, 6, 8, 9, 11, 12, 14, 15, 17, 18};
    unsigned len = 0;
    const char *error = NULL;
    wait_no_key_pressed();
    for (;;) {
        heading("CXCE  /  SET LOCAL TIME");
        text_at(12, 52, "YYYY-MM-DD HH:MM:SS", AQUA);
        text_at(12, 81, input, PAPER);
        text_at(12, 122, error ? error : "TYPE 14 DIGITS", GOLD);
        text_at(12, 164, "DEL   ERASE", PAPER);
        text_at(12, 187, "ENTER SAVE CLOCK", PAPER);
        text_at(12, 210, "ESC   CANCEL", PAPER);
        publish();
        int k;
        while ((k = digit_key()) < 0 && !KEY(DEL) && !KEY(ENTER) && !KEY(RET) && !KEY(ESC))
            msleep(15);
        if (KEY(ESC))
            break;
        error = NULL;
        if (k >= 0) {
            if (len < 14)
                input[pos[len++]] = '0' + k;
        } else if (KEY(DEL)) {
            if (len)
                input[pos[--len]] = '_';
        } else if (len == 14 && (KEY(ENTER) || KEY(RET))) {
            struct Date t = {parse_n(input, 4),
                             parse_n(input + 5, 2),
                             parse_n(input + 8, 2),
                             parse_n(input + 11, 2),
                             parse_n(input + 14, 2),
                             parse_n(input + 17, 2),
                             0};
            uint32_t value = date_seconds(t);
            if (!value)
                error = "INVALID DATE OR TIME";
            else if (write_reference(value))
                break;
            else
                error = "CLOCK WRITE FAILED";
        }
        wait_no_key_pressed();
    }
    wait_no_key_pressed();
}
static void status_panel(void) {
    wait_no_key_pressed();
    uint32_t last = ~0u, usb = ~0u;
    for (;;) {
        uint32_t raw = raw_clock();
        sample_usb();
        if (raw != last || usb != otg_raw) {
            last = raw;
            usb = otg_raw;
            char now[] = "0000-00-00 00:00:00", rtc[] = "RTC 0000000000", bat[] = "START EST.   000%";
            date_line(now, as_date(wall_time()));
            digits(rtc + 4, raw, 10);
            heading("CXCE 0.2  /  CX II");
            text_at(12, 47, now, PAPER);
            text_at(12, 67,
                    !time_ok   ? "T TO SET LOCAL TIME"
                    : anchored ? "CALIBRATED RTC"
                               : "RTC UTC+8",
                    AQUA);
            text_at(12, 87, rtc, PAPER);
            text_at(12, 118, powered ? "POWER  USB" : "POWER  BATTERY", AQUA);
            if (level >= 0) {
                digits(bat + 13, level, 3);
                if (level < 100)
                    bat[13] = ' ';
            }
            text_at(12, 138, level < 0 ? "START LEVEL  UNKNOWN" : bat, PAPER);
            text_at(12, 167, "T CLOCK    S SAVE IN CE", GOLD);
            text_at(12, 197, "ESC OR 1   BACK TO CE", PAPER);
            publish();
        }
        if (KEY(ESC) || KEY(1) || KEY(I))
            break;
        if (KEY(T)) {
            adjust_clock();
            last = ~0u;
        }
        msleep(50);
    }
    wait_no_key_pressed();
}
static int save_dialog(int exiting) {
    heading("CXCE  /  SAVE");
    text_at(12, 74, "SAVING AND CHECKING", AQUA);
    text_at(12, 106, "KEEP THE CX II ON", PAPER);
    publish();
    int ok = checkpoint();
    if (ok && !exiting) {
        heading("CXCE  /  SAVE");
        text_at(12, 80, "SAVE VERIFIED", AQUA);
        publish();
        msleep(450);
    } else if (!ok) {
        heading("CXCE  /  SAVE ERROR");
        text_at(12, 54, "SAVE FAILED", GOLD);
        text_at(12, 85, "CHECK FREE SPACE", PAPER);
        text_at(12, 126, "ENTER TO RETURN TO CE", PAPER);
        text_at(12, 157, "S TO RETRY IN CE", PAPER);
        text_at(12, 188, "CTRL ESC IN CE TO QUIT", PAPER);
        text_at(12, 209, "WITHOUT SAVING", GOLD);
        publish();
        wait_no_key_pressed();
        while (!KEY(ENTER) && !KEY(RET))
            msleep(25);
    }
    wait_no_key_pressed();
    return ok;
}
