/* CXCE - Ndless front end. */
#include "gauge.h"
#include "panel.h"
static int lcd;
static int clamp(int n, int max) { return n < 0 ? 0 : n > max ? max : n; }

static int hint;
static void show_screen(void) {
    static int old_x = -1, old_y = -1;
    if (hint && raw_clock() - start_rtc >= 5) {
        hint = 0;
        video_changed = 1;
    }
    if (!video_changed && mouse_x == old_x && mouse_y == old_y)
        return;
    old_x = mouse_x;
    old_y = mouse_y;
    video_changed = 0;
    static const uint8_t arrow[] = {0x80, 0xc0, 0xe0, 0xf0, 0xf8, 0xfc, 0xfe,
                                    0xff, 0xf0, 0xd8, 0x98, 0x0c, 0x0c};
    static const uint8_t fill[] = {0, 0, 0x40, 0x60, 0x70, 0x78, 0x7c, 0x60, 0x40, 0, 0, 0, 0};
    /* lcd_blit is synchronous. Change at most 8x13 pixels and restore
     * them before returning to the guest or writing a checkpoint. */
    uint16_t under[13][8];
    for (int j = 0; j < 13 && j + mouse_y < 240; j++)
        for (int i = 0; i < 8 && i + mouse_x < 320; i++)
            if (arrow[j] & (128 >> i)) {
                uint16_t *q = screen + (mouse_y + j) * 320 + mouse_x + i;
                under[j][i] = *q;
                *q = fill[j] & (128 >> i) ? 0xffff : 0;
            }
    if (hint) {
        memcpy(panel, screen, sizeof panel);
        fillbox(0, 0, 320, 24, DARK);
        text_at(8, 5, hint == 1 ? "T TO SET CXCE CLOCK" : "PREVIOUS SAVE RESTORED", GOLD);
        lcd_blit(panel, SCR_320x240_565);
    } else
        lcd_blit(screen, SCR_320x240_565);
    for (int j = 0; j < 13 && j + mouse_y < 240; j++)
        for (int i = 0; i < 8 && i + mouse_x < 320; i++)
            if (arrow[j] & (128 >> i))
                screen[(mouse_y + j) * 320 + mouse_x + i] = under[j][i];
}
static void run(int argc, char **argv) {
    if (!argc || !argv[0] || enable_relative_paths(argv))
        fail("Open WinCE from its own folder.");
    if (!is_cx2)
        fail("Requires TI-Nspire CX II");
    level = startup_level();
    read_reference();
    open_image();
    start_video();
    restore_session();
    initialize();
    if (restore)
        budget = 5000;
    if (!lcd_init(SCR_320x240_565))
        fail("RGB565 LCD unavailable");
    lcd = 1;
    start_rtc = raw_clock();
    wall_time();
    hint = rolled_back ? 2 : !time_ok;
    show_screen();
    wait_no_key_pressed();
    touchpad_info_t *info = touchpad_getinfo();
    int valid = 0, last_x = 0, last_y = 0, rx = 0, ry = 0, was = 0, queue = 0, held = 0;
    unsigned next = 0;
    for (;;) {
        int quit = KEY(ESC);
        if (quit && KEY(CTRL))
            break;
        if (quit || KEY(S) || KEY(T) || KEY(1) || KEY(I)) {
            int clock = !quit && KEY(T), status = !quit && (KEY(1) || KEY(I));
            hint = 0;
            valid = rx = ry = queue = was = held = 0;
            if (pen)
                set_pen(0);
            if (clock)
                adjust_clock();
            else if (status)
                status_panel();
            else if (save_dialog(quit) && quit)
                break;
            show_screen();
            continue;
        }
        touchpad_report_t tp = {0};
        if (info && info->width && info->height && !touchpad_scan(&tp) && tp.contact) {
            if (valid) {
                rx += (tp.x - last_x) * 420;
                ry += (last_y - tp.y) * 320;
                mouse_x += rx / info->width;
                mouse_y += ry / info->height;
                rx %= info->width;
                ry %= info->height;
            }
            last_x = tp.x;
            last_y = tp.y;
            valid = 1;
        } else
            valid = rx = ry = 0;
        int step = KEY(SHIFT) ? 1 : 4;
        mouse_x = clamp(mouse_x + step * (!!KEY(6) - !!KEY(4)), 319);
        mouse_y = clamp(mouse_y + step * (!!KEY(2) - !!KEY(8)), 239);
        int start = KEY(0);
        int dbl = KEY(9);
        int press = tp.pressed || KEY(5) || KEY(ENTER) || KEY(RET) || start || dbl;
        if (press && !was && !queue && !pen) {
            if (start) {
                mouse_x = 22;
                mouse_y = 227;
            }
            x = mouse_x;
            y = mouse_y;
            queue = dbl ? 4 : 2;
            held = !dbl && !start;
            next = ticks;
        }
        was = press;
        if (held && !press)
            held = 0;
        if (pen && held) {
            x = mouse_x;
            y = mouse_y;
        }
        show_screen();
        unsigned begin = executed;
        for (int i = 0; i < 16; i++) {
            if (queue && (int32_t)(ticks - next) >= 0 && !(pen && held)) {
                set_pen(!pen);
                queue--;
                next = ticks + (pen ? 55 : 85);
            }
            millisecond();
            if (executed - begin >= 25000)
                break;
        }
        if (executed - begin < 11000)
            msleep(4);
    }
}
static int finish(void) {
    if (lcd) {
        lcd_init(SCR_TYPE_INVALID);
        wait_no_key_pressed();
    }
    if (problem)
        show_msgbox("CXCE", problem);
    return !!problem;
}
