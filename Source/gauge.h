/* Optional startup estimate from the TI-OS status bar in Documents.
 * Accept only a bounded vertical battery outline with a continuous run
 * of red/yellow/green fill at the bottom. Never assume a full battery. */
static int bar_sample(unsigned short color) {
    unsigned r = color >> 11, g = (color >> 5) & 63, b = color & 31;
    if (r >= 23 && g >= 46 && b >= 23)
        return 1;
    if ((g >= 29 && g > 2 * b + 14) || (r >= 22 && g < 32 && b < 13))
        return 2;
    return 0;
}
static int startup_level(void) {
    scr_type_t type = lcd_type();
    if (type != SCR_320x240_565 && type != SCR_240x320_565)
        return -1;
    const volatile uint16_t *p = REAL_SCREEN_BASE_ADDRESS;
    uintptr_t addr = (uintptr_t)p;
    if ((addr & 1) || (addr - 0x10000000u > 0x4000000u - 153600u &&
                       addr - 0xa4000000u > 0x40000u - 153600u && addr != 0xa8000000u))
        return -1;
    uint8_t a[28][36];
    for (unsigned j = 0; j < 28; j++)
        for (unsigned i = 0; i < 36; i++) {
            unsigned sx = 284 + i;
            a[j][i] = bar_sample(p[type == SCR_240x320_565 ? sx * 240 + j : j * 320 + sx]);
        }
    int best = 0, result = -1;
    for (int right = 35; right >= 19; right--)
        for (int width = 6; width <= 13; width++) {
            int left = right - width;
            for (int bottom = 23; bottom >= 12; bottom--)
                for (int h = 10; h <= 19 && h <= bottom; h++) {
                    int top = bottom - h;
                    if (a[bottom][left + width / 2] != 1 || a[top][left + width / 2] != 1)
                        continue;
                    int rim = 0, filled = 0, blank = 0, bad = 0;
                    for (int i = left + 1; i < right; i++)
                        rim += (a[top][i] == 1) + (a[bottom][i] == 1);
                    if (rim < 2 * (width - 2))
                        continue;
                    for (int j = bottom - 1; j > top; j--) {
                        rim += (a[j][left] == 1) + (a[j][right] == 1);
                        int count = 0, white = 0;
                        for (int i = left + 1; i < right; i++) {
                            count += a[j][i] == 2;
                            white += a[j][i] == 1;
                        }
                        if (white * 2 > width)
                            bad++;
                        if (count * 2 >= width - 1) {
                            if (blank > 1)
                                bad++;
                            filled++;
                        } else if (filled)
                            blank++;
                        else if (bottom - j > 2)
                            bad++;
                    }
                    if (bad || filled < 2 || rim < 2 * (h + width - 2) - 4 || rim <= best)
                        continue;
                    best = rim;
                    int n = (filled * 4 + (h - 1) / 2) / (h - 1);
                    result = 25 * (n ? n : 1);
                }
        }
    return result;
}
