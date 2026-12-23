// SETUP: the drawing of the main list (the controls, each row, the scroll bar) and the Tab5 text.
#include "app_settings_priv.h"
#include "theme.h"
#include "tfn/theme_text.h"  // (AMOLED NERO: the text in Lato)
#include "tfn_id.h"

#ifdef CONFIG_TFN_REGION_IL
#define LANG_NAME (settings_lang_all() == 0 ? "ENGLISH" : "HEBREW")  // the value of APP LANGUAGE
#endif

// the about row: values read once a second
uint32_t set_free_int, set_free_ps, set_free_fs;
float set_chip_c = NAN;  // the temperature of the chip (board_chip_temp, once a second)

// ---------------------------------------------------------------- drawing the list

// AMOLED NERO: a control box of glass with round corners (under a finger: the solid accent; on: gold glass)
static void glass_ctl(int x, int y, int w, int h, bool hot, bool on)
{
    if (hot) {
        ui_rrect(x, y, w, h, h / 4, set_c_accent);
        return;
    }
    theme_glass_box(x, y, w, h, h / 4, on ? THEME_GLASS_GOLD : THEME_GLASS_KEY);
}

// the card of row i at y: a box with a line at its left (AMOLED NERO: a card of glass). (With CONFIG_TFN_THEMES off
// it is the plain code: the same firmware as with no themes.)
#if CONFIG_TFN_THEMES
static void row_card(int i, int y)
{
    if (theme_glass()) {
        theme_glass_box(LIST_X, y, LIST_W, ROW_H - 6, ROW_H / 5, THEME_GLASS_CARD);
        return;
    }
    gfx_fill_rect(LIST_X, y, LIST_W, ROW_H - 4, (i & 1) ? set_c_card2 : set_c_card);
    gfx_fill_rect(LIST_X, y, 3, ROW_H - 4, set_c_line);
}
#define ROW_CARD(i, y) row_card(i, y)
#else
#define ROW_CARD(i, y)                                                                                                 \
    do {                                                                                                               \
        gfx_fill_rect(LIST_X, y, LIST_W, ROW_H - 4, (i & 1) ? set_c_card2 : set_c_card);                               \
        gfx_fill_rect(LIST_X, y, 3, ROW_H - 4, set_c_line);                                                            \
    } while (0)
#endif

// AMOLED NERO: the ON / OFF switch of the glass look: a pill (on: gold glass) with a white knob, at the right end of the
// box of the control
static void glass_switch(int x, int y, int w, bool on, bool hot)
{
    const int h = CTL_H - 8, sw = 2 * h - 6, sx = x + w - sw, sy = y + 4;
    if (hot) {
        ui_rrect(sx, sy, sw, h, h / 2, set_c_accent);
    } else if (on) {
        theme_glass_box(sx, sy, sw, h, h / 2, THEME_GLASS_GOLD);
    } else {
        theme_glass_box(sx, sy, sw, h, h / 2, THEME_GLASS_CARD);
    }
    const int kr = h / 2 - 4;
    ui_circle(on ? sx + sw - h / 2 : sx + h / 2, sy + h / 2, kr, on ? THEME_SETUP_KNOB : set_c_dim, 255);
    gfx_text_center_in(x, w - sw - 4, y + CTL_H / 2 - 7, on ? "ON" : "OFF", 1, on ? set_c_text : set_c_dim);
}

// AMOLED NERO: a bar of glass (a track, the gold fill to the value; VOLUME: the part over 100 and its mark) and the
// value in the face of the figures
static void glass_bar(int y, int value, int max, bool hot, bool vol)
{
    const int x = BAR_X, by = y + BAR_DY, h = 22, fill = value * BAR_W / max, f100 = vol ? 100 * BAR_W / max : BAR_W;
    char val[8];
    snprintf(val, sizeof(val), "%d%%", vol ? value : value * 100 / max);
    theme_glass_box(x, by, BAR_W, h, h / 2, THEME_GLASS_CARD);
    if (fill > 0) {
        ui_rrect(x, by, fill < f100 ? fill : f100, h, h / 2, hot ? set_c_accent : THEME_SETUP_BAR);
    }
    if (fill > f100) {
        ui_rrect(x + f100 - h / 2, by, fill - f100 + h / 2, h, h / 2, THEME_SETUP_BOOST);
    }
    if (vol) {
        gfx_fill_rect(x + f100 - 1, by - 3, 2, h + 6, set_c_text);
    }
    const kfont_t *f = theme_kf_num(&KF_TEXT);
    ui_text_c(f, x + BAR_W / 2, by + h / 2 + f->asc / 2, val, set_c_text);
}

static void button(int x, int y, int w, int h, const char *label, int scale, bool hot, bool on)
{
    if (theme_glass()) {
        glass_ctl(x, y, w, h, hot, on);
    } else {
        gfx_fill_rect(x, y, w, h, hot ? set_c_accent : (on ? set_c_box_on : set_c_box));
        gfx_frame_rect(x, y, w, h, 1, set_c_line);
    }
    gfx_text_center_in(x, w, y + (h - 7 * scale) / 2, label, scale, hot ? THEME_SETUP_TEXT_HOT : set_c_text);
}

// max: the end of the bar. vol: the VOLUME bar (0..AUDIO_VOL_MAX): the text is the value, a mark at 100, and the part
// over 100 (the boost) in orange
static void bar_v(int y, int value, int max, bool hot, bool vol)
{
    if (theme_glass()) {
        glass_bar(y, value, max, hot, vol);
        return;
    }
    char buf[8];
    int fill = value * BAR_W / max;
    gfx_fill_rect(BAR_X, y + BAR_DY, BAR_W, 22, set_c_box);
    const int f100 = vol ? 100 * BAR_W / max : BAR_W;
    gfx_fill_rect(BAR_X, y + BAR_DY, fill < f100 ? fill : f100, 22, hot ? set_c_accent : THEME_SETUP_BAR);
    if (fill > f100) {
        gfx_fill_rect(BAR_X + f100, y + BAR_DY, fill - f100, 22, THEME_SETUP_BOOST);
    }
    if (vol) {
        gfx_fill_rect(BAR_X + f100 - 1, y + BAR_DY - 3, 2, 28, set_c_text);
    }
    gfx_frame_rect(BAR_X, y + BAR_DY, BAR_W, 22, 1, set_c_line);
    snprintf(buf, sizeof(buf), "%d%%", vol ? value : value * 100 / max);
    gfx_text_center_in(BAR_X, BAR_W, y + BAR_DY + 4, buf, 2, set_c_text);
}
static void bar(int y, int value, int max, bool hot)
{
    bar_v(y, value, max, hot, false);
}
// the bar of row i is lit: under a finger, or the wheel changes it (set_edit)
static bool bar_hot(int i, int c)
{
    return set_active == c || (set_edit && set_focus_row() == i);
}

// an ON/OFF switch: a pill with a knob
// the second line of SOUND OUT (the CoreS3): the headphones that did not start tell why
// the same in two short lines (the BOX rows: the text must end before the button at the right)
static void usbsnd_sub2(int m, const char **a, const char **b)
{
    *a = "SPEAKER, COMPUTER";
    *b = "OR USB-C HEADPHONES";
    if (m != 2) {
        return;
    }
    if (usb_phones_state() == UP_FAILED) {
        *a = "THE HEADPHONES";
        *b = "DID NOT START";
    } else if (usb_phones_cable()) {
        *a = "UNPLUG THE PC OR";
        *b = "CHARGER CABLE";
    } else if (usb_phones_state() == UP_PLAYING) {
        *a = "THE SOUND GOES TO";
        *b = "THE HEADPHONES";
    } else {
        *a = "PLUG IN THE USB-C";
        *b = "HEADPHONES";
    }
}
// STORE SOURCE: the setting (the button) and the source of the store now, in two short lines (AUTO: the manager
// when the board knows a manager, else the static store)
static const char *store_name(void)
{
    static const char *const N[3] = {"AUTO", "MANAGER", "STATIC"};
    int m = tfn_sstore_mode();
    return N[m >= TFN_SS_AUTO && m <= TFN_SS_STATIC ? m : TFN_SS_AUTO];
}
static void store_lines(const char **a, const char **b)
{
    *a = tfn_sstore_mode() == TFN_SS_AUTO ? "AUTO, NOW FROM" : "ONLY FROM";
    *b = tfn_sstore_active() ? "THE STATIC STORE" : "THE MANAGER";
}
static void store_btn(int cy)
{
    const char *n = store_name();
    int sc = gfx_text_width(n, 2) <= RIGHT_W - 8 ? 2 : 1;  // (the big text when it fits in the button)
    button(RIGHT_X, cy, RIGHT_W, CTL_H, n, sc, set_active == CTRL_STORE, true);
}
static const char *usbsnd_sub(int m)
{
    if (m == 2 && usb_phones_state() == UP_FAILED) {
        return "THE USB DEVICE DOES NOT WORK";
    }
    if (m == 2 && usb_phones_cable()) {
        return "UNPLUG THE PC OR CHARGER CABLE";
    }
    if (m == 2 && usb_phones_state() == UP_PLAYING) {
        return "THE SOUND GOES TO THE HEADPHONES";
    }
    if (m == 2) {
        return "PLUG IN THE USB-C HEADPHONES";
    }
    return "THE SPEAKER, A COMPUTER (USB), USB-C HEADPHONES";
}
static void toggle(int y, bool on, bool hot)
{
    int x = RIGHT_X, w = RIGHT_W;
    if (theme_glass()) {
        glass_switch(x, y, w, on, hot);
        return;
    }
    gfx_fill_rect(x, y, w, CTL_H, hot ? set_c_accent : (on ? set_c_box_on : set_c_box));
    gfx_frame_rect(x, y, w, CTL_H, 1, set_c_line);
    int kx = on ? x + w - 38 : x + 4;
    gfx_fill_rect(kx, y + 4, 34, CTL_H - 8, THEME_SETUP_KNOB);
    gfx_text_center_in(on ? x : x + 38, w - 38, y + CTL_H / 2 - 7, on ? "ON" : "OFF", 2,
                       hot ? THEME_SETUP_TEXT_HOT : set_c_text);
}

static void arrow_btn(int x, int y, bool left, bool hot)
{
    button(x, y, BTN_W, CTL_H, left ? "<" : ">", 2, hot, false);
}

// SCREEN SLEEP and POWER OFF: < and the value box (a tap on the box goes to the next value)
static void value_ctl(int cy, const char *val, int c_prev, int c_next)
{
    bool hot = set_active == c_next;
    arrow_btn(SLP_PREV_X, cy, true, set_active == c_prev);
    if (theme_glass()) {
        glass_ctl(SLP_NEXT_X, cy, SLP_NEXT_W, CTL_H, hot, false);
    } else {
        gfx_fill_rect(SLP_NEXT_X, cy, SLP_NEXT_W, CTL_H, hot ? set_c_accent : set_c_box);
        gfx_frame_rect(SLP_NEXT_X, cy, SLP_NEXT_W, CTL_H, 1, set_c_line);
    }
    gfx_text_center_in(SLP_NEXT_X, SLP_NEXT_W - 20, cy + CTL_H / 2 - 7, val, 2,
                       hot ? THEME_SETUP_TEXT_HOT : set_c_text);
    gfx_text(SLP_NEXT_X + SLP_NEXT_W - 18, cy + CTL_H / 2 - 7, ">", 2, hot ? THEME_SETUP_TEXT_HOT : set_c_dim);
}
static void sleep_ctl(int cy)
{
    value_ctl(cy, SLEEP_NAMES[g_settings.sleep], CTRL_SLEEP_PREV, CTRL_SLEEP_NEXT);
}
static void pwoff_ctl(int cy)
{
    value_ctl(cy, POWER_OFF_NAMES[power_off_choice()], CTRL_PWOFF_PREV, CTRL_PWOFF_NEXT);
}
static void deep_ctl(int cy)
{
    value_ctl(cy, POWER_DEEP_NAMES[power_deep_choice()], CTRL_DEEP_PREV, CTRL_DEEP_NEXT);
}

// HOTSPOT: < mode > and START / STOP
static void hotspot_ctl(int cy, bool on)
{
    hotspot_mode_t m = wifi_hotspot_mode();
    arrow_btn(HS_PREV_X, cy, true, set_active == CTRL_HS_PREV);
    if (HS_NEXT_X - HS_PREV_X - BTN_W >= 30) {  // (the Watcher: the mode is on the name line)
        gfx_text_center_in(HS_PREV_X + BTN_W + 2, HS_NEXT_X - HS_PREV_X - BTN_W - 4, cy + CTL_H / 2 - 7,
                           HOTSPOT_MODE_NAMES[m], 2, m == HOTSPOT_OFF ? set_c_dim : set_c_accent);
    }
    arrow_btn(HS_NEXT_X, cy, false, set_active == CTRL_HS_NEXT);
    button(RIGHT_X, cy, RIGHT_W, CTL_H, on ? "STOP" : "START", 2, set_active == CTRL_HS_START, on);
}

// WEB PAGE: QR CODE, or START HOTSPOT when there is no web page
static void web_ctl(int cy, bool page)
{
    if (page) {
        button(RIGHT_X, cy, RIGHT_W, CTL_H, "QR CODE", 2, set_active == CTRL_WEB, false);
        return;
    }
    bool hot = set_active == CTRL_WEB;
    if (theme_glass()) {
        glass_ctl(RIGHT_X, cy, RIGHT_W, CTL_H, hot, true);
    } else {
        gfx_fill_rect(RIGHT_X, cy, RIGHT_W, CTL_H, hot ? set_c_accent : set_c_box_on);
        gfx_frame_rect(RIGHT_X, cy, RIGHT_W, CTL_H, 1, set_c_line);
    }
    gfx_text_center_in(RIGHT_X, RIGHT_W, cy + CTL_H / 2 - 14, "START", 2, hot ? THEME_SETUP_TEXT_HOT : set_c_text);
    gfx_text_center_in(RIGHT_X, RIGHT_W, cy + CTL_H / 2 + 6, "HOTSPOT", 1, hot ? THEME_SETUP_TEXT_HOT : set_c_text);
}

// TILT SCALE: - , the value box (AUTO or MANUAL and the scale; a tap: AUTO / MANUAL), +
static void ascale_ctl(int y, int cy)
{
    char buf[24];
    bool hot = set_active == CTRL_AS_MODE, au = imu_accel_scale_auto();
    button(MINUS_X, cy, BTN_W, CTL_H, "-", 2, set_active == CTRL_AS_MINUS, false);
    if (theme_glass()) {
        glass_ctl(BAR_X, cy, BAR_W, CTL_H, hot, au);
    } else {
        gfx_fill_rect(BAR_X, cy, BAR_W, CTL_H, hot ? set_c_accent : (au ? set_c_box_on : set_c_box));
        gfx_frame_rect(BAR_X, cy, BAR_W, CTL_H, 1, set_c_line);
    }
    snprintf(buf, sizeof(buf), "%s X%.2f", au ? "AUTO" : "SET", (double)imu_accel_scale());
    gfx_text_center_in(BAR_X, BAR_W, cy + CTL_H / 2 - 7, buf, 2, hot ? THEME_SETUP_TEXT_HOT : set_c_text);
    button(PLUS_X, cy, BTN_W, CTL_H, "+", 2, set_active == CTRL_AS_PLUS, false);
    (void)y;
}

// TILT TEST: a ring with a ball that shows the tilt, center at (TILT_CX, ccy)
static void tilt_ctl(int ccy)
{
    int cx = TILT_CX;
    gfx_ring(cx, ccy, TILT_R, TILT_R - 2, set_active == CTRL_TILT ? set_c_accent : set_c_line);
    gfx_fill_rect(cx - TILT_R + 4, ccy, 2 * TILT_R - 8, 1, set_c_box);
    gfx_fill_rect(cx, ccy - TILT_R + 4, 1, 2 * TILT_R - 8, set_c_box);
    if (imu_ok()) {
        float gx, gy;
        imu_tilt_logical(&gx, &gy);
        float m = sqrtf(gx * gx + gy * gy);
        if (m > 1.0f) {
            gx /= m;
            gy /= m;
        }
        int dx = (int)(gx * (TILT_R - 7)), dy = (int)(gy * (TILT_R - 7));
        gfx_fill_circle(cx + dx, ccy + dy, 5, THEME_SETUP_BALL);
        gfx_fill_rect(cx + dx - 2, ccy + dy - 2, 2, 2, THEME_SETUP_BALL_SHINE);
    } else {
        gfx_text_center_in(cx - 40, 80, ccy - 3, "NO IMU", 1, THEME_SETUP_TILT_FAULT);
    }
}

// The ABOUT row: the device ID (tfn_id.h) at the right end of the line at y. left = the right end of the text before
// it on that line: with too little room, or with no ID yet, the row shows no ID.
static void about_id(int y, int left, char *buf, size_t bsz)
{
    if (!tfn_id_str()[0]) {
        return;
    }
    snprintf(buf, bsz, "ID %s", tfn_id_str());
    const int x = LIST_X + LIST_W - 8 - gfx_text_width(buf, 1);
    if (x >= left + 8) {
        gfx_text(x, y, buf, 1, set_c_dim);
    }
}

// CHARGE LIMIT (power.h): the button with the limit now (a tap: the next one); returns the index in POWER_CHG_PCT
static int chglim_ctl(int cy)
{
    static const char *const L[POWER_CHG_CHOICES] = {"80%", "90%", "100%"};
    const int i = power_charge_limit();
    button(RIGHT_X, cy, RIGHT_W, CTL_H, L[i], 1, set_active == CTRL_CHGLIM, i < POWER_CHG_CHOICES - 1);
    return i;
}

#if SET_WIDE
#define SUB_R (RIGHT_X - 8)  // the end of the line under the name in a row with a control at RIGHT_X
// THE TWO TEXTS OF A ROW: the name (scale 2) and the line under it (scale 1, colour c), from TEXT_X. The line must end
// before right (the left end of the control of the row). A longer line takes two lines, broken at a space, and the name
// goes up (as in the HOTSPOT row).
static void row_text(int y, const char *name, const char *sub, uint16_t c, int right)
{
    const int room = right - TEXT_X;
    int cut = -1;
    char a[96];
    if (gfx_text_width(sub, 1) > room) {
        for (int i = 0; sub[i] && i < (int)sizeof(a) - 1; i++) {
            if (sub[i] != ' ') {
                continue;
            }
            memcpy(a, sub, (size_t)i);
            a[i] = 0;
            if (gfx_text_width(a, 1) > room) {
                break;
            }
            cut = i;
        }
    }
    if (cut < 0) {
        gfx_text(TEXT_X, y + 12, name, 2, set_c_text);
        gfx_text(TEXT_X, y + 32, sub, 1, c);
        return;
    }
    memcpy(a, sub, (size_t)cut);
    a[cut] = 0;
    gfx_text(TEXT_X, y + 6, name, 2, set_c_text);
    gfx_text(TEXT_X, y + 26, a, 1, c);
    gfx_text(TEXT_X, y + 38, sub + cut + 1, 1, c);
}
// the DEVELOPER MODE row (a protected build: ADMIN ACCESS) and ON / OFF
static void row_dev(int y, int cy)
{
    row_text(y, GUARD_BUILD ? "ADMIN ACCESS" : "DEVELOPER MODE",
             GUARD_BUILD ? "UNLOCK WITH YOUR WEB PASSWORD" : "APP FILES WITH NO SIGNATURE CAN RUN", set_c_dim, SUB_R);
    toggle(cy, GUARD_BUILD ? device_guard_local_admin() : tfn_dev_mode(), set_active == CTRL_DEV);
}
// the TRUSTED PUBLISHERS row: the count of the keys and OPEN
static void row_pub(int y, int cy, char *buf, size_t bsz)
{
    snprintf(buf, bsz, "%d BUILT-IN STORE KEY%s, %d ADDED", tfn_pub_builtin_count(),
             tfn_pub_builtin_count() == 1 ? "" : "S", tfn_pub_count());
    row_text(y, "TRUSTED PUBLISHERS", buf, set_c_dim, SUB_R);
    button(RIGHT_X, cy, RIGHT_W, CTL_H, "OPEN", 2, set_active == CTRL_PUB, false);
}
// the POOL row: the state of the pool (pool_page.h) and OPEN
static void row_pool(int y, int cy, char *buf, size_t bsz)
{
    pool_page_row_text(buf, (int)bsz);
    row_text(y, "POOL", buf, set_c_dim, SUB_R);
    button(RIGHT_X, cy, RIGHT_W, CTL_H, "OPEN", 2, set_active == CTRL_POOL, false);
}
// the STORE SOURCE row: the source of the store now and AUTO / MANAGER / STATIC
static void row_store(int y, int cy, char *buf, size_t bsz)
{
    const char *a, *b;
    store_lines(&a, &b);
    snprintf(buf, bsz, "%s %s", a, b);
    row_text(y, "STORE SOURCE", buf, set_c_dim, SUB_R);
    store_btn(cy);
}
// the TILT SCALE row: the value of the sensor and - , AUTO / SET, +
static void row_ascale(int y, int cy, char *buf, size_t bsz)
{
    snprintf(buf, bsz, "SENSOR %.2f G STILL", (double)imu_raw_g());
    row_text(y, "TILT SCALE", buf, set_c_dim, MINUS_X - 8);
    ascale_ctl(y, cy);
}
// the WIFI row: the state in one line and NETWORKS / SET UP
static void row_wifi(int y, int cy, char *buf, size_t bsz)
{
    uint16_t sc = set_wifi_line(buf, bsz);
    row_text(y, "WIFI", buf, sc, SUB_R);
    button(RIGHT_X, cy, RIGHT_W, CTL_H, wifi_state() == WIFI_CONNECTED ? "NETWORKS" : "SET UP", 2,
           set_active == CTRL_WIFI, false);
}
// the TILT TEST row: the text and the ring with the ball
static void row_tilt(int y)
{
    row_text(y, "TILT TEST", "TAP: THIS POSITION IS LEVEL", set_c_dim, TILT_CX - TILT_R - 8);
    tilt_ctl(y + (ROW_H - 4) / 2);
}
// the TILT CALIBRATE row: the state and OPEN
static void row_tcal(int y, int cy)
{
    row_text(y, "TILT CALIBRATE",
             imu_accel_cal_on() ? "ON: THE 6 SIDES ARE MEASURED" : "OFF. FOR A SENSOR THAT READS WRONG", set_c_dim,
             SUB_R);
    button(RIGHT_X, cy, RIGHT_W, CTL_H, "OPEN", 2, set_active == CTRL_TCAL, false);
}
// the POWER OFF and DEEP IDLE rows (on the battery): the text and < value >
static void row_battery(int r, int y, int cy)
{
    const bool deep = r == R_DEEP;
    row_text(y, deep ? "DEEP IDLE" : "POWER OFF",
             deep ? "ON BATTERY: CHECK FOR NEWS THIS OFTEN" : "SCREEN OFF THIS LONG, ON BATTERY", set_c_dim,
             SLP_PREV_X - 8);
    if (deep) {
        deep_ctl(cy);
    } else {
        pwoff_ctl(cy);
    }
}
// the WAKE ON MOVE row: the state and ON / OFF
static void row_move(int y, int cy)
{
    bool on = store_get("wake_mv", 1) != 0;
    row_text(y, "WAKE ON MOVE",
             on ? "A MOVE LIGHTS THE SCREEN AND KEEPS IT ON" : "ONLY A TOUCH OR A KEY (A BOARD IN A BAG STAYS DARK)",
             set_c_dim, SUB_R);
    toggle(cy, on, set_active == CTRL_MOVE);
}
// the SCREEN KEY row: the state and ON / OFF
static void row_skey(int y, int cy)
{
    bool on = settings_screen_key();
    row_text(y, "SCREEN KEY", on ? "BOOT: THE SCREEN OFF AND ON. PWR IN THE MENU: OFF" : "OFF: THE KEYS ACT AS BEFORE",
             set_c_dim, SUB_R);
    toggle(cy, on, set_active == CTRL_SKEY);
}
// the WEB PAGE row: the address and QR CODE (or START HOTSPOT)
static void row_web(int y, int cy, char *buf, size_t bsz)
{
    const char *ip = wifi_web_ip();
    gfx_text(TEXT_X, y + 8, "WEB PAGE", 2, set_c_text);
    if (ip) {
        snprintf(buf, bsz, "http://%s", ip);
        gfx_text(TEXT_X, y + 30, buf, 2, set_c_accent);
    } else {
        gfx_text(TEXT_X, y + 30, "NO WEB PAGE NOW", 2, set_c_dim);
    }
    web_ctl(cy, ip != NULL);
}
// the WEB PASSWORD row: the state and SET / CHANGE
static void row_webpass(int y, int cy)
{
    bool on = web_auth_on();
    row_text(y, "WEB PASSWORD",
             on ? "ON: THE WEB PAGE AND ITS API NEED IT" : "OFF: EACH DEVICE ON THE WIFI CAN USE THE PAGE",
             on ? THEME_SETUP_OK : THEME_SETUP_WARN, SUB_R);
    button(RIGHT_X, cy, RIGHT_W, CTL_H, on ? "CHANGE" : "SET", 2, set_active == CTRL_WEBPASS, false);
}
// the FRIENDS row: the count, the name of this board and OPEN
static void row_friends(int y, int cy, char *buf, size_t bsz)
{
    snprintf(buf, bsz, "%d FRIEND%s. THIS BOARD: %s", friends_count(), friends_count() == 1 ? "" : "S",
             GUARD_BUILD && !device_guard_local_admin() ? "ADMIN ACCESS REQUIRED" : friends_my_name());
    row_text(y, "FRIENDS", buf, set_c_dim, SUB_R);
    button(RIGHT_X, cy, RIGHT_W, CTL_H, "OPEN", 2, set_active == CTRL_FRIENDS, false);
}
// the NOTIFICATIONS row: the count of the notices and OPEN
static void row_notify(int y, int cy, char *buf, size_t bsz)
{
    int un = notify_unread(NULL);
    if (!notify_all_on()) {
        snprintf(buf, bsz, "ALL OFF");
    } else {
        snprintf(buf, bsz, "%d NOTICE%s, %d UNREAD. THE APPS, SOUND, DO NOT DISTURB", notify_count(),
                 notify_count() == 1 ? "" : "S", un);
    }
    row_text(y, "NOTIFICATIONS", buf, set_c_dim, SUB_R);
    button(RIGHT_X, cy, RIGHT_W, CTL_H, "OPEN", 2, set_active == CTRL_NOTIFY, false);
}
// the STANDBY row: on or off, the face, OPEN
static void row_standby(int y, int cy, char *buf, size_t bsz)
{
    snprintf(buf, bsz, "%s. AT A WAKE AND AFTER 1 MIN IN THE MENU", standby_state_text());
    row_text(y, "STANDBY", buf, set_c_dim, SUB_R);
    button(RIGHT_X, cy, RIGHT_W, CTL_H, "OPEN", 2, set_active == CTRL_STANDBY, false);
}
// the TEMPERATURE row: the temperature of the chip in green, yellow or red
static void row_temp(int y, char *buf, size_t bsz)
{
    // An info line with the temperature. The value is in the Rubik face at the right (green, yellow from
    // 60 C, red from 75 C), a degree ring and C.
#if BOARD_UI_TABLET  // (the Tab5 has the ESP32-P4)
    row_text(y, "TEMPERATURE", "THE CHIP (ESP32-P4), READ EACH SECOND", set_c_dim, SUB_R);
#else
    row_text(y, "TEMPERATURE", "THE CHIP (ESP32-S3), READ EACH SECOND", set_c_dim, SUB_R);
#endif
    const bool ok = !isnan(set_chip_c);
    if (ok) {
        snprintf(buf, bsz, "%.1f", (double)set_chip_c);
    } else {
        snprintf(buf, bsz, "--");
    }
    const uint16_t tc = !ok               ? set_c_dim
                        : set_chip_c < 60 ? THEME_SETUP_LEVEL_OK
                        : set_chip_c < 75 ? THEME_SETUP_LEVEL_WARN
                                          : THEME_SETUP_LEVEL_HIGH;
    const int cw = ui_text_w(&KF_BIG, "C"), tw = ui_text_w(&KF_BIG, buf), base = y + (ROW_H - 4) / 2 + KF_BIG.asc / 2;
    const int cx = RIGHT_X + RIGHT_W - cw, rx = cx - 7, tx = rx - 7 - tw;
    ui_text(&KF_BIG, tx, base, buf, tc);
    ui_ring(rx, base - KF_BIG.asc + 4, 4, 2, tc, 255);
    ui_text(&KF_BIG, cx, base, "C", tc);
}
// the ABOUT row: the firmware, the memory, the files, the time up, the addresses
static void row_about(int y, char *buf, size_t bsz)
{
    gfx_text(TEXT_X, y + 4, "ABOUT", 2, set_c_text);
    snprintf(buf, bsz, "FIRMWARE %s (%s)", ota_version(), ota_slot());
    gfx_text(TEXT_X + 76, y + 8, buf, 1, set_c_text);
    about_id(y + 8, TEXT_X + 76 + gfx_text_width(buf, 1), buf, bsz);
    // (the lines of the font are taller than the dot lines: two columns of two lines, 16 px apart)
    snprintf(buf, bsz, "MEMORY %lu KB + %lu KB", (unsigned long)(set_free_int / 1024),
             (unsigned long)(set_free_ps / 1024));
    gfx_text(TEXT_X, y + 22, buf, 1, set_c_dim);
    snprintf(buf, bsz, "FILES %lu.%lu MB FREE", (unsigned long)(set_free_fs / 1024),
             (unsigned long)(set_free_fs % 1024 * 10 / 1024));
    gfx_text(TEXT_X, y + 38, buf, 1, set_c_dim);
    const int x2 = TEXT_X + 220;
    int64_t up = esp_timer_get_time() / 1000000;
    snprintf(buf, bsz, "UP %d:%02d:%02d   GAMEPAD NAME: %s", (int)(up / 3600), (int)(up / 60 % 60), (int)(up % 60),
             bt_pad_name());
    gfx_text(x2, y + 22, buf, 1, set_c_dim);
    char a[24] = "-", b[24] = "OFF";
    if (wifi_state() == WIFI_CONNECTED) {
        snprintf(a, sizeof(a), "%s", wifi_ip());
    }
    if (wifi_hotspot_on()) {
        snprintf(b, sizeof(b), "%s", wifi_hotspot_ip());
    }
    snprintf(buf, bsz, "WIFI %s   HOTSPOT %s", a, b);
    gfx_text(x2, y + 38, buf, 1, set_c_dim);
}

// VIBRATION (the level) and TOUCH VIBRATION (the ticks of the menus): the boards with a motor (BOARD_HAPTIC)
static void row_haptic(int r, int y, int cy)
{
    static const char *const L[4] = {"OFF", "LIGHT", "NORMAL", "STRONG"};
    if (r == R_HAPTIC) {
        row_text(y, "VIBRATION", "GAMES, NOTICES, ALARMS, KEYS", set_c_dim, SUB_R);
        button(RIGHT_X, cy, RIGHT_W, CTL_H, L[haptic_level()], 1, set_active == CTRL_HAPTIC, haptic_level() > 0);
    } else {
        row_text(y, "TOUCH VIBRATION", "A TICK AT EACH CLICK OF THE MENUS", set_c_dim, SUB_R);
        toggle(cy, haptic_ui_on(), set_active == CTRL_HAPUI);
    }
}

// CHARGE LIMIT: the limit now and what it gives
static void row_chglim(int y, int cy, char *buf, size_t bsz)
{
    const int c = chglim_ctl(cy);
    if (c < POWER_CHG_CHOICES - 1) {
        snprintf(buf, bsz, "STOPS NEAR %d%%: A LONGER BATTERY LIFE", POWER_CHG_PCT[c]);
    } else {
        snprintf(buf, bsz, "FULL CHARGE: THE MOST TIME ON BATTERY");
    }
    row_text(y, "CHARGE LIMIT", buf, set_c_dim, SUB_R);
}

// the rows with a button at the right that opens a page or changes one setting
static void row_open(int r, int y, int cy, char *buf, size_t bsz)
{
    if (r == R_HAPTIC || r == R_HAPUI) {
        row_haptic(r, y, cy);
        return;
    }
    if (r == R_CHGLIM) {
        row_chglim(y, cy, buf, bsz);
        return;
    }
    if (r == R_DEV) {
        row_dev(y, cy);
        return;
    }
    (r == R_PUB       ? row_pub
     : r == R_POOL    ? row_pool
     : r == R_STORE   ? row_store
     : r == R_STANDBY ? row_standby
                      : row_notify)(y, cy, buf, bsz);
}

static void draw_row(int i, int64_t now)
{
    int r = set_rows[i];
    int y = set_row_y(i);
    if (y + ROW_H < 0 || y >= SCR_H) {
        return;
    }
    ROW_CARD(i, y);
    int cy = y + CTL_Y;
    char buf[96];
    switch (r) {
    case R_VOLUME:
    case R_BRIGHT: {
        bool v = r == R_VOLUME;
        gfx_text(TEXT_X, y + 20, v ? "VOLUME" : "BRIGHTNESS", 2, set_c_text);
        button(MINUS_X, cy, BTN_W, CTL_H, "-", 2, set_active == (v ? CTRL_VOL_MINUS : CTRL_BRI_MINUS), false);
        if (v) {
            bar_v(y, g_settings.volume, AUDIO_VOL_MAX, bar_hot(i, CTRL_VOL_BAR), true);
        } else {
            bar(y, g_settings.brightness - 10, 245, bar_hot(i, CTRL_BRI_BAR));
        }
        button(PLUS_X, cy, BTN_W, CTL_H, "+", 2, set_active == (v ? CTRL_VOL_PLUS : CTRL_BRI_PLUS), false);
        break;
    }
    case R_SOUND:
        row_text(y, "SOUND", "ALL SOUND AND MUSIC", set_c_dim, SUB_R);
        toggle(cy, !g_settings.mute, set_active == CTRL_SOUND);
        break;
    case R_UISND:
        row_text(y, "UI SOUNDS", "THE TICKS AND CLICKS OF THE MENUS", set_c_dim, SUB_R);
        toggle(cy, audio_ui_sounds(), set_active == CTRL_UISND);
        break;
    case R_USBSND:
        if (usb_phones_supported()) {  // (the CoreS3: three places for the sound)
            static const char *const M[3] = {"SPEAKER", "COMPUTER", "HEADPHONES"};
            int m = usb_audio_mode();
            row_text(y, "SOUND OUT", usbsnd_sub(m), set_c_dim, SUB_R);
            button(RIGHT_X, cy, RIGHT_W, CTL_H, M[m], 1, set_active == CTRL_USBSND, m != 0);
            break;
        }
        row_text(y, "SOUND TO USB", "TO A COMPUTER, NOT THE SPEAKER", set_c_dim, SUB_R);
        toggle(cy, usb_audio_setting(), set_active == CTRL_USBSND);
        break;
    case R_ROTATE:
        row_text(y, "AUTO ROTATE", "TURN THE PICTURE WITH THE BOARD", set_c_dim, SUB_R);
        toggle(cy, g_settings.auto_rotate, set_active == CTRL_ROTATE);
        break;
#ifdef CONFIG_TFN_REGION_IL
    case R_LANG:
        row_text(y, "APP LANGUAGE", "ALL APPS; EACH APP CAN CHANGE IT IN ITS PANEL", set_c_dim, SUB_R);
        button(RIGHT_X, cy, RIGHT_W, CTL_H, LANG_NAME, 1, set_active == CTRL_LANG, true);
        break;
#endif
    case R_SLEEP:
        row_text(y, "SCREEN SLEEP", "DIM, THEN OFF, WITH NO ACTIVITY", set_c_dim, SLP_PREV_X - 8);
        sleep_ctl(cy);
        break;
    case R_POWER:
    case R_DEEP:
        row_battery(r, y, cy);
        break;
    case R_MOVE:
        row_move(y, cy);
        break;
    case R_SKEY:
        row_skey(y, cy);
        break;
    case R_WIFI:
        row_wifi(y, cy, buf, sizeof(buf));
        break;
    case R_HOTSPOT: {
        bool on = wifi_hotspot_on();
        gfx_text(TEXT_X, y + 6, "HOTSPOT", 2, set_c_text);
        if (on) {
            int n = wifi_hotspot_clients();
            snprintf(buf, sizeof(buf), "%.12s  %d PHONE%s", wifi_hotspot_ssid(), n, n == 1 ? "" : "S");
            gfx_text(TEXT_X, y + 26, buf, 1, THEME_SETUP_OK);
            int left = wifi_hotspot_left_s();  // the 2-minute hotspot of AUTO (no phone on it)
            // (the line must end before the < of the mode)
            if (left >= 0 && n == 0) {
                snprintf(buf, sizeof(buf), "TAP: QR CODE. OFF IN %d:%02d", left / 60, left % 60);
            } else {
                snprintf(buf, sizeof(buf), "TAP HERE: QR CODE");
            }
            gfx_text(TEXT_X, y + 38, buf, 1, set_c_dim);
        } else {
            gfx_text(TEXT_X, y + 26, "OWN OPEN WIFI FOR THE", 1, set_c_dim);
            gfx_text(TEXT_X, y + 38, "WEB PAGE (NO WIFI NEAR)", 1, set_c_dim);
        }
        hotspot_ctl(cy, on);
        break;
    }
    case R_WEB:
        row_web(y, cy, buf, sizeof(buf));
        break;
    case R_WEBPASS:
        row_webpass(y, cy);
        break;
    case R_FRIENDS:
        row_friends(y, cy, buf, sizeof(buf));
        break;
    case R_HAPTIC:
    case R_HAPUI:
    case R_CHGLIM:
    case R_DEV:
    case R_NOTIFY:
    case R_STANDBY:
    case R_PUB:
    case R_POOL:
    case R_STORE:
        row_open(r, y, cy, buf, sizeof(buf));
        break;
    case R_TILT:
        row_tilt(y);
        break;
    case R_TCAL:
        row_tcal(y, cy);
        break;
    case R_TOUCH: {
        float tm[6];
        row_text(y, "TOUCH TEST", input_touch_cal_get(tm) ? "CALIBRATION: ON" : "CALIBRATION: OFF", set_c_dim, SUB_R);
        button(RIGHT_X, cy, RIGHT_W, CTL_H, "OPEN", 2, set_active == CTRL_TOUCH, false);
        break;
    }
    case R_ASCALE:
        row_ascale(y, cy, buf, sizeof(buf));
        break;
    case R_TEMP:
        row_temp(y, buf, sizeof(buf));
        break;
    case R_MEM: {
        // The free RAM (a full PSRAM stops the load of a big app: "NO MEMORY FOR ...")
        char val[16];
        snprintf(val, sizeof(val), "%lu.%lu MB", (unsigned long)(set_free_ps / 1048576),
                 (unsigned long)(set_free_ps % 1048576 * 10 / 1048576));
        const int vx = RIGHT_X + RIGHT_W - gfx_text_width(val, 3);
        snprintf(buf, sizeof(buf), "PSRAM AT THE RIGHT; INTERNAL RAM %lu KB", (unsigned long)(set_free_int / 1024));
        row_text(y, "FREE MEMORY", buf, set_c_dim, vx - 8);
        const uint16_t mc = set_free_ps >= 2048u * 1024  ? THEME_SETUP_LEVEL_OK
                            : set_free_ps >= 768u * 1024 ? THEME_SETUP_LEVEL_WARN
                                                         : THEME_SETUP_LEVEL_HIGH;
        gfx_text(vx, y + (ROW_H - 4) / 2 - 10, val, 3, mc);
        break;
    }
    default:
        row_about(y, buf, sizeof(buf));
        break;
    }
}
#else
// a short note at the right end of the name line
static void note(int y, const char *s, uint16_t c);
// the POWER OFF and DEEP IDLE rows (on the battery)
static void row_battery_n(int r, int y, int cy)
{
    const bool deep = r == R_DEEP;
    gfx_text(TEXT_X, y + 6, deep ? "DEEP IDLE" : "POWER OFF", 2, set_c_text);
    note(y, deep ? "CHECK ON BATTERY" : "IDLE ON BATTERY", set_c_dim);
    if (deep) {
        deep_ctl(cy);
    } else {
        pwoff_ctl(cy);
    }
}
static void note(int y, const char *s, uint16_t c)
{
    gfx_text(NOTE_R - gfx_text_width(s, 1), y + 10, s, 1, c);
}

// the WiFi state in two short lines (the button is at the right of them)
static uint16_t wifi_lines(char *a, char *b, int len)
{
    b[0] = 0;
    switch (wifi_state()) {
    case WIFI_CONNECTED:
        snprintf(a, len, "ON %.*s", NAME_N, wifi_ssid());
        snprintf(b, len, "%s", wifi_ip());
        return THEME_SETUP_OK;
    case WIFI_CONNECTING:
        snprintf(a, len, "CONNECTING TO");
        snprintf(b, len, "%.*s...", NAME_N - 3, wifi_ssid());
        return set_c_dim;
    case WIFI_FAILED:
        snprintf(a, len, "COULD NOT CONNECT");
        snprintf(b, len, "TO %.*s", NAME_N - 3, wifi_ssid());
        return THEME_SETUP_FAULT;
    default:
        snprintf(a, len, "%s", wifi_saved() ? "SAVED, NOT" : "NOT CONNECTED");
        if (wifi_saved()) {
            snprintf(b, len, "CONNECTED");
        }
        return set_c_dim;
    }
}

// the WIFI row: the state in two lines and NETWORKS / SET UP
static void row_wifi(int y, int cy, char *buf, char *b2, size_t b2sz)
{
    gfx_text(TEXT_X, y + 6, "WIFI", 2, set_c_text);
    uint16_t sc = wifi_lines(buf, b2, b2sz);
    gfx_text(TEXT_X, cy + 10, buf, 1, sc);
    gfx_text(TEXT_X, cy + 22, b2, 1, sc);
    button(RIGHT_X, cy, RIGHT_W, CTL_H, wifi_state() == WIFI_CONNECTED ? "NETWORKS" : "SET UP", 2,
           set_active == CTRL_WIFI, false);
}
// the HOTSPOT row: the name, the state, the mode and START / STOP
static void row_hotspot(int y, int cy, char *buf, size_t bsz)
{
    bool on = wifi_hotspot_on();
    gfx_text(TEXT_X, y + 6, "HOTSPOT", 2, set_c_text);
    if (on) {
        int n = wifi_hotspot_clients();
        int left = wifi_hotspot_left_s();  // the 2-minute hotspot of AUTO (no phone on it)
        if (left >= 0 && n == 0) {
            snprintf(buf, bsz, "%.12s  OFF IN %d:%02d", wifi_hotspot_ssid(), left / 60, left % 60);
        } else {
            snprintf(buf, bsz, "%.12s  %d PHONE%s", wifi_hotspot_ssid(), n, n == 1 ? "" : "S");
        }
        note(y, buf, THEME_SETUP_OK);
    } else {
        note(y, BOARD_ROUND ? HOTSPOT_MODE_NAMES[wifi_hotspot_mode()] : "OWN OPEN WIFI", set_c_dim);
    }
    hotspot_ctl(cy, on);
}
// the WEB PAGE row: the address and QR CODE (or START HOTSPOT)
static void row_web(int y, int cy, char *buf, size_t bsz)
{
    const char *ip = wifi_web_ip();
    gfx_text(TEXT_X, y + 6, "WEB PAGE", 2, set_c_text);
    if (ip) {
        snprintf(buf, bsz, "http://%s", ip);
        gfx_text(TEXT_X, cy + 10, buf, 1, set_c_accent);
        gfx_text(TEXT_X, cy + 22, "OPEN IN A BROWSER", 1, set_c_dim);
    } else {
        gfx_text(TEXT_X, cy + 16, "NO WEB PAGE NOW", 1, set_c_dim);
    }
    web_ctl(cy, ip != NULL);
}
// the WEB PASSWORD row: the state and SET / CHANGE
static void row_webpass(int y, int cy)
{
    bool on = web_auth_on();
    uint16_t c = on ? THEME_SETUP_OK : THEME_SETUP_WARN;
    gfx_text(TEXT_X, y + 6, "WEB PASSWORD", 2, set_c_text);
    gfx_text(TEXT_X, cy + 10, on ? "ON: THE PAGE" : "OFF: OPEN TO", 1, c);
    gfx_text(TEXT_X, cy + 22, on ? "NEEDS IT" : "THE WIFI", 1, c);
    button(RIGHT_X, cy, RIGHT_W, CTL_H, on ? "CHANGE" : "SET", 2, set_active == CTRL_WEBPASS, false);
}
// the FRIENDS row: the count, the name of this board and OPEN
static void row_friends(int y, int cy, char *buf, size_t bsz)
{
    gfx_text(TEXT_X, y + 6, "FRIENDS", 2, set_c_text);
    snprintf(buf, bsz, "%d FRIEND%s", friends_count(), friends_count() == 1 ? "" : "S");
    gfx_text(TEXT_X, cy + 10, buf, 1, set_c_dim);
    gfx_text(TEXT_X, cy + 22, GUARD_BUILD && !device_guard_local_admin() ? "ADMIN ACCESS REQUIRED" : friends_my_name(),
             1, set_c_dim);
    button(RIGHT_X, cy, RIGHT_W, CTL_H, "OPEN", 2, set_active == CTRL_FRIENDS, false);
}
// the NOTIFICATIONS row: the count of the notices, the unread ones and OPEN
static void row_notify(int y, int cy, char *buf, size_t bsz)
{
    gfx_text(TEXT_X, y + 6, "NOTIFICATIONS", 2, set_c_text);
    if (!notify_all_on()) {
        snprintf(buf, bsz, "ALL OFF");
    } else {
        snprintf(buf, bsz, "%d NOTICE%s", notify_count(), notify_count() == 1 ? "" : "S");
    }
    gfx_text(TEXT_X, cy + 10, buf, 1, set_c_dim);
    snprintf(buf, bsz, "%d UNREAD", notify_unread(NULL));
    gfx_text(TEXT_X, cy + 22, buf, 1, set_c_dim);
    button(RIGHT_X, cy, RIGHT_W, CTL_H, "OPEN", 2, set_active == CTRL_NOTIFY, false);
}
// the STANDBY row: on or off, the face, OPEN
static void row_standby(int y, int cy, char *buf, size_t bsz)
{
    gfx_text(TEXT_X, y + 6, "STANDBY", 2, set_c_text);
    snprintf(buf, bsz, "%s", standby_state_text());
    gfx_text(TEXT_X, cy + 10, buf, 1, set_c_dim);
    gfx_text(TEXT_X, cy + 22, "AT A WAKE", 1, set_c_dim);
    button(RIGHT_X, cy, RIGHT_W, CTL_H, "OPEN", 2, set_active == CTRL_STANDBY, false);
}
// the TRUSTED PUBLISHERS row: the count of the keys and OPEN
static void row_pub(int y, int cy, char *buf, size_t bsz)
{
    gfx_text(TEXT_X, y + 6, "PUBLISHERS", 2, set_c_text);
    snprintf(buf, bsz, "%d BUILT IN", tfn_pub_builtin_count());
    gfx_text(TEXT_X, cy + 10, buf, 1, set_c_dim);
    snprintf(buf, bsz, "%d ADDED", tfn_pub_count());
    gfx_text(TEXT_X, cy + 22, buf, 1, set_c_dim);
    button(RIGHT_X, cy, RIGHT_W, CTL_H, "OPEN", 2, set_active == CTRL_PUB, false);
}
// the POOL row: the state of the pool (pool_page.h) and OPEN
static void row_pool(int y, int cy, char *buf, size_t bsz)
{
    gfx_text(TEXT_X, y + 6, "POOL", 2, set_c_text);
    pool_page_row_text(buf, (int)bsz);
    gfx_text(TEXT_X, cy + 10, buf, 1, set_c_dim);
    gfx_text(TEXT_X, cy + 22, "BOARDS, MANAGER", 1, set_c_dim);
    button(RIGHT_X, cy, RIGHT_W, CTL_H, "OPEN", 2, set_active == CTRL_POOL, false);
}
// the STORE SOURCE row: the source of the store now and AUTO / MANAGER / STATIC
static void row_store(int y, int cy, char *buf, size_t bsz)
{
    const char *a, *b;
    (void)buf;
    (void)bsz;
    store_lines(&a, &b);
    gfx_text(TEXT_X, y + 6, "STORE SOURCE", 2, set_c_text);
    gfx_text(TEXT_X, cy + 10, a, 1, set_c_dim);
    gfx_text(TEXT_X, cy + 22, b, 1, set_c_dim);
    store_btn(cy);
}
// the TEMPERATURE row: the temperature of the chip in green, yellow or red
static void row_temp(int y, int cy, char *buf, size_t bsz)
{
    gfx_text(TEXT_X, y + 6, "TEMPERATURE", 2, set_c_text);
    gfx_text(TEXT_X, cy + 10, "THE CHIP", 1, set_c_dim);
    const bool ok = !isnan(set_chip_c);
    if (ok) {
        snprintf(buf, bsz, "%.1f C", (double)set_chip_c);
    } else {
        snprintf(buf, bsz, "--");
    }
    const uint16_t tc = !ok               ? set_c_dim
                        : set_chip_c < 60 ? THEME_SETUP_LEVEL_OK
                        : set_chip_c < 75 ? THEME_SETUP_LEVEL_WARN
                                          : THEME_SETUP_LEVEL_HIGH;
    gfx_text(RIGHT_X + RIGHT_W - gfx_text_width(buf, 2), cy + 4, buf, 2, tc);
}
// the FREE MEMORY row: the free PSRAM in green, yellow or red
static void row_mem(int y, int cy, char *buf, size_t bsz)
{
    gfx_text(TEXT_X, y + 6, "FREE MEMORY", 2, set_c_text);
    snprintf(buf, bsz, "PSRAM; INTERNAL %lu KB", (unsigned long)(set_free_int / 1024));
    gfx_text(TEXT_X, cy + 10, buf, 1, set_c_dim);
    snprintf(buf, bsz, "%lu.%lu MB", (unsigned long)(set_free_ps / 1048576),
             (unsigned long)(set_free_ps % 1048576 * 10 / 1048576));
    const uint16_t mc = set_free_ps >= 2048u * 1024  ? THEME_SETUP_LEVEL_OK
                        : set_free_ps >= 768u * 1024 ? THEME_SETUP_LEVEL_WARN
                                                     : THEME_SETUP_LEVEL_HIGH;
    gfx_text(RIGHT_X + RIGHT_W - gfx_text_width(buf, 2), cy + 4, buf, 2, mc);
}
// the ABOUT row: the firmware, the memory, the files, the time up, the addresses
static void row_about(int y, char *buf, size_t bsz)
{
    gfx_text(TEXT_X, y + 6, "ABOUT", 2, set_c_text);
    about_id(y + 10, TEXT_X + gfx_text_width("ABOUT", 2), buf, bsz);
    const int ap = 11, a0 = 21;  // (the small face needs 11 px between two lines; the last line must end where the
                                 // dot font ended: the list stops there)
    // (the firmware name can be long, a DEV build: a line of its own, not at the right of the title)
    snprintf(buf, bsz, "FIRMWARE %s", ota_version());
    gfx_text(TEXT_X, y + a0 + 0 * ap, buf, 1, set_c_text);
    snprintf(buf, bsz, "MEMORY %lu KB + %lu KB", (unsigned long)(set_free_int / 1024),
             (unsigned long)(set_free_ps / 1024));
    gfx_text(TEXT_X, y + a0 + 1 * ap, buf, 1, set_c_dim);
    int64_t up = esp_timer_get_time() / 1000000;
    snprintf(buf, bsz, "FILES %lu.%lu MB FREE   UP %d:%02d:%02d", (unsigned long)(set_free_fs / 1024),
             (unsigned long)(set_free_fs % 1024 * 10 / 1024), (int)(up / 3600), (int)(up / 60 % 60), (int)(up % 60));
    gfx_text(TEXT_X, y + a0 + 2 * ap, buf, 1, set_c_dim);
    snprintf(buf, bsz, "GAMEPAD: %.29s", bt_pad_name());
    gfx_text(TEXT_X, y + a0 + 3 * ap, buf, 1, set_c_dim);
    char a[24] = "-", b[24] = "OFF";
    if (wifi_state() == WIFI_CONNECTED) {
        snprintf(a, sizeof(a), "%s", wifi_ip());
    }
    if (wifi_hotspot_on()) {
        snprintf(b, sizeof(b), "%s", wifi_hotspot_ip());
    }
    snprintf(buf, bsz, "WIFI %s  HOTSPOT %s", a, b);
    gfx_text(TEXT_X, y + a0 + 4 * ap, buf, 1, set_c_dim);
}

// VIBRATION (the level) and TOUCH VIBRATION (the ticks of the menus): the boards with a motor (BOARD_HAPTIC)
static void row_haptic(int r, int y, int cy)
{
    static const char *const L[4] = {"OFF", "LIGHT", "NORMAL", "STRONG"};
    const bool lv = r == R_HAPTIC;
    gfx_text(TEXT_X, y + 6, lv ? "VIBRATION" : "TOUCH VIBRATION", 2, set_c_text);
    gfx_text(TEXT_X, cy + 10, lv ? "GAMES, NOTICES," : "A TICK AT EACH", 1, set_c_dim);
    gfx_text(TEXT_X, cy + 22, lv ? "ALARMS, KEYS" : "CLICK OF THE MENUS", 1, set_c_dim);
    if (lv) {
        button(RIGHT_X, cy, RIGHT_W, CTL_H, L[haptic_level()], 1, set_active == CTRL_HAPTIC, haptic_level() > 0);
    } else {
        toggle(cy, haptic_ui_on(), set_active == CTRL_HAPUI);
    }
}

#if BOARD_LED_RING
// RING LIGHT (the level) and RING GLOW (the weak light while the screen is on): the boards with a ring of lights
static void row_ring(int r, int y, int cy)
{
    static const char *const L[4] = {"OFF", "LIGHT", "NORMAL", "STRONG"};
    const bool lv = r == R_RING;
    gfx_text(TEXT_X, y + 6, lv ? "RING LIGHT" : "RING GLOW", 2, set_c_text);
    gfx_text(TEXT_X, cy + 10, lv ? "KNOB, VOLUME," : "A WEAK LIGHT WHILE", 1, set_c_dim);
    gfx_text(TEXT_X, cy + 22, lv ? "NOTICES, ALARMS" : "THE SCREEN IS ON", 1, set_c_dim);
    if (lv) {
        button(RIGHT_X, cy, RIGHT_W, CTL_H, L[led_ring_level()], 1, set_active == CTRL_RING, led_ring_level() > 0);
    } else {
        toggle(cy, led_ring_glow(), set_active == CTRL_GLOW);
    }
}
#endif

#if CONFIG_TFN_FREE_ROTATE
// ROTATE: the mode of the free turn (rotate.h)
static void row_frot(int y, int cy)
{
    static const char *const M[ROT_MODES] = {"4-WAY", "8-WAY", "FREE"};
    const int m = rot_mode_saved();
    gfx_text(TEXT_X, y + 6, "ROTATE", 2, set_c_text);
    gfx_text(TEXT_X, cy + 10,
             m == ROT_FREE   ? "ANY ANGLE"
             : m == ROT_8WAY ? "STEPS OF 45"
                             : "STEPS OF 90",
             1, set_c_dim);
    gfx_text(TEXT_X, cy + 22, "WITH AUTO ROTATE", 1, set_c_dim);
    button(RIGHT_X, cy, RIGHT_W, CTL_H, M[m], 1, set_active == CTRL_FROT, m != ROT_4WAY);
}
// the rows of "default" in draw_row(): ROTATE and ABOUT
#define ROW_DEFAULT(r, y, cy, buf, n) ((r) == R_FROT ? row_frot((y), (cy)) : row_about((y), (buf), (n)))
#elif BOARD_SCREEN_TURN
// ORIENTATION: which side of the board is up
static void row_turn(int y, int cy)
{
    static const char *const D[4] = {"0", "90", "180", "270"};
    const int q = board_screen_turn();
    gfx_text(TEXT_X, y + 6, "ORIENTATION", 2, set_c_text);
    gfx_text(TEXT_X, cy + 10, "TURN THE PICTURE", 1, set_c_dim);
    gfx_text(TEXT_X, cy + 22, "BY 90 DEGREES", 1, set_c_dim);
    button(RIGHT_X, cy, RIGHT_W, CTL_H, D[q], 1, set_active == CTRL_ROTATE, q != 0);
}
// the rows of "default" in draw_row(): ORIENTATION, the ring of lights, KNOB SPEED and ABOUT
static void row_default(int r, int y, int cy, char *buf, size_t bsz)
{
    if (r == R_TURN) {
        row_turn(y, cy);
        return;
    }
#if BOARD_LED_RING
    if (r == R_RING || r == R_GLOW) {
        row_ring(r, y, cy);
        return;
    }
#endif
#if BOARD_WHEEL_RATE
    if (r == R_KNOB) {
        const int v = input_wheel_rate();
        gfx_text(TEXT_X, y + 6, "KNOB SPEED", 2, set_c_text);
        gfx_text(TEXT_X, cy + 10, v > KNOB_RATE_DEF ? "STEPS FOR" : "FOR ONE STEP", 1, set_c_dim);
        gfx_text(TEXT_X, cy + 22, v > KNOB_RATE_DEF ? "EACH CLICK" : "OF THE MENUS", 1, set_c_dim);
        button(RIGHT_X, cy, RIGHT_W, CTL_H, KNOB_RATE_NAMES[v], 1, set_active == CTRL_KNOB, v != KNOB_RATE_DEF);
        return;
    }
#endif
    row_about(y, buf, bsz);
}
#define ROW_DEFAULT row_default
#else
#define ROW_DEFAULT(r, y, cy, buf, n) row_about((y), (buf), (n))
#endif

// the SCREEN KEY row: the state and ON / OFF
static void row_skey(int y, int cy)
{
    bool on = settings_screen_key();
    gfx_text(TEXT_X, y + 6, "SCREEN KEY", 2, set_c_text);
    gfx_text(TEXT_X, cy + 10, on ? "PWR IN THE MENU" : "OFF: THE KEYS", 1, set_c_dim);
    gfx_text(TEXT_X, cy + 22, on ? "TURNS IT OFF" : "ACT AS BEFORE", 1, set_c_dim);
    toggle(cy, on, set_active == CTRL_SKEY);
}

// CHARGE LIMIT: the limit now and what it gives, in two short lines
static void row_chglim(int y, int cy, char *buf, size_t bsz)
{
    const int c = chglim_ctl(cy);
    const bool full = c == POWER_CHG_CHOICES - 1;
    snprintf(buf, bsz, "STOPS NEAR %d%%:", POWER_CHG_PCT[c]);
    gfx_text(TEXT_X, y + 6, "CHARGE LIMIT", 2, set_c_text);
    gfx_text(TEXT_X, cy + 10, full ? "FULL CHARGE:" : buf, 1, set_c_dim);
    gfx_text(TEXT_X, cy + 22, full ? "MOST TIME ON BATTERY" : "LONGER BATTERY LIFE", 1, set_c_dim);
}

#if CONFIG_TFN_UPDATER
// the UPDATES row: the firmware from the update server
static void row_update(int y, int cy, char *buf, size_t bsz)
{
    gfx_text(TEXT_X, y + 6, "UPDATES", 2, set_c_text);
    updater_page_row_text(buf, bsz);
    gfx_text(TEXT_X, cy + 10, "FIRMWARE", 1, set_c_dim);
    gfx_text(TEXT_X, cy + 22, buf, 1, set_c_dim);
    button(RIGHT_X, cy, RIGHT_W, CTL_H, "OPEN", 2, set_active == CTRL_UPDATE, false);
}
#endif
// the rows with a button at the right that opens a page or changes one setting
static void row_open(int r, int y, int cy, char *buf, size_t bsz)
{
    if (r == R_HAPTIC || r == R_HAPUI) {
        row_haptic(r, y, cy);
        return;
    }
    if (r == R_CHGLIM) {
        row_chglim(y, cy, buf, bsz);
        return;
    }
#if CONFIG_TFN_UPDATER
    if (r == R_UPDATE) {
        row_update(y, cy, buf, bsz);
        return;
    }
#endif
    if (r == R_TEMP || r == R_MEM) {
        (r == R_TEMP ? row_temp : row_mem)(y, cy, buf, bsz);
        return;
    }
    (r == R_PUB       ? row_pub
     : r == R_POOL    ? row_pool
     : r == R_STORE   ? row_store
     : r == R_STANDBY ? row_standby
                      : row_notify)(y, cy, buf, bsz);
}

static void draw_row(int i, int64_t now)
{
    int r = set_rows[i];
    int y = set_row_y(i);
    if (y + ROW_H < 0 || y >= SCR_H) {
        return;
    }
    ROW_CARD(i, y);
    int cy = y + CTL_Y;
    char buf[96], b2[48];
    switch (r) {
    case R_VOLUME:
    case R_BRIGHT: {
        bool v = r == R_VOLUME;
        gfx_text(TEXT_X, y + 6, v ? "VOLUME" : "BRIGHTNESS", 2, set_c_text);
        button(MINUS_X, cy, BTN_W, CTL_H, "-", 2, set_active == (v ? CTRL_VOL_MINUS : CTRL_BRI_MINUS), false);
        if (v) {
            bar_v(y, g_settings.volume, AUDIO_VOL_MAX, bar_hot(i, CTRL_VOL_BAR), true);
        } else {
            bar(y, g_settings.brightness - 10, 245, bar_hot(i, CTRL_BRI_BAR));
        }
        button(PLUS_X, cy, BTN_W, CTL_H, "+", 2, set_active == (v ? CTRL_VOL_PLUS : CTRL_BRI_PLUS), false);
        break;
    }
    case R_SOUND:
        gfx_text(TEXT_X, y + 6, "SOUND", 2, set_c_text);
        gfx_text(TEXT_X, cy + 10, "ALL SOUND", 1, set_c_dim);  // (two lines: the smooth font of the 1.75C is wider)
        gfx_text(TEXT_X, cy + 22, "AND MUSIC", 1, set_c_dim);
        toggle(cy, !g_settings.mute, set_active == CTRL_SOUND);
        break;
    case R_UISND:
        gfx_text(TEXT_X, y + 6, "UI SOUNDS", 2, set_c_text);
        gfx_text(TEXT_X, cy + 10, "TICKS AND CLICKS", 1, set_c_dim);
        gfx_text(TEXT_X, cy + 22, "OF THE MENUS", 1, set_c_dim);
        toggle(cy, audio_ui_sounds(), set_active == CTRL_UISND);
        break;
    case R_USBSND:
        if (usb_phones_supported()) {  // (the CoreS3: three places for the sound)
            static const char *const M[3] = {"SPEAKER", "COMPUTER", "HEADPHONES"};
            int m = usb_audio_mode();
            const char *l1, *l2;
            usbsnd_sub2(m, &l1, &l2);
            gfx_text(TEXT_X, y + 6, "SOUND OUT", 2, set_c_text);
            gfx_text(TEXT_X, cy + 10, l1, 1, set_c_dim);
            gfx_text(TEXT_X, cy + 22, l2, 1, set_c_dim);
            button(RIGHT_X, cy, RIGHT_W, CTL_H, M[m], 1, set_active == CTRL_USBSND, m != 0);
            break;
        }
        gfx_text(TEXT_X, y + 6, "SOUND TO USB", 2, set_c_text);
        gfx_text(TEXT_X, cy + 10, "TO A COMPUTER,", 1, set_c_dim);
        gfx_text(TEXT_X, cy + 22, "NOT THE SPEAKER", 1, set_c_dim);
        toggle(cy, usb_audio_setting(), set_active == CTRL_USBSND);
        break;
    case R_ROTATE:
        gfx_text(TEXT_X, y + 6, "AUTO ROTATE", 2, set_c_text);
        gfx_text(TEXT_X, cy + 10, "TURN THE PICTURE", 1, set_c_dim);
        gfx_text(TEXT_X, cy + 22, "WITH THE BOARD", 1, set_c_dim);
        toggle(cy, g_settings.auto_rotate, set_active == CTRL_ROTATE);
        break;
#ifdef CONFIG_TFN_REGION_IL
    case R_LANG:
        gfx_text(TEXT_X, y + 6, "APP LANGUAGE", 2, set_c_text);
        gfx_text(TEXT_X, cy + 10, "ALL APPS; EACH APP", 1, set_c_dim);
        gfx_text(TEXT_X, cy + 22, "CAN CHANGE IT", 1, set_c_dim);
        button(RIGHT_X, cy, RIGHT_W, CTL_H, LANG_NAME, 1, set_active == CTRL_LANG, true);
        break;
#endif
    case R_DEV:
        gfx_text(TEXT_X, y + 6, GUARD_BUILD ? "ADMIN ACCESS" : "DEVELOPER", 2, set_c_text);
        gfx_text(TEXT_X, cy + 10, GUARD_BUILD ? "YOUR WEB" : "APPS WITH NO", 1, set_c_dim);
        gfx_text(TEXT_X, cy + 22, GUARD_BUILD ? "PASSWORD" : "SIGNATURE RUN", 1, set_c_dim);
        toggle(cy, GUARD_BUILD ? device_guard_local_admin() : tfn_dev_mode(), set_active == CTRL_DEV);
        break;
    case R_SLEEP:
        gfx_text(TEXT_X, y + 6, "SCREEN SLEEP", 2, set_c_text);
        note(y, "DIM, THEN OFF", set_c_dim);
        sleep_ctl(cy);
        break;
    case R_POWER:
    case R_DEEP:
        row_battery_n(r, y, cy);
        break;
    case R_MOVE: {
        bool on = store_get("wake_mv", 1) != 0;
        gfx_text(TEXT_X, y + 6, "WAKE ON MOVE", 2, set_c_text);
        gfx_text(TEXT_X, cy + 10, on ? "A MOVE LIGHTS" : "ONLY A TOUCH", 1, set_c_dim);
        gfx_text(TEXT_X, cy + 22, on ? "THE SCREEN" : "OR A KEY", 1, set_c_dim);
        toggle(cy, on, set_active == CTRL_MOVE);
        break;
    }
    case R_SKEY:
        row_skey(y, cy);
        break;
    case R_WIFI:
        row_wifi(y, cy, buf, b2, sizeof(b2));
        break;
    case R_HOTSPOT:
        row_hotspot(y, cy, buf, sizeof(buf));
        break;
    case R_WEB:
        row_web(y, cy, buf, sizeof(buf));
        break;
    case R_WEBPASS:
        row_webpass(y, cy);
        break;
    case R_FRIENDS:
        row_friends(y, cy, buf, sizeof(buf));
        break;
    case R_HAPTIC:
    case R_HAPUI:
    case R_CHGLIM:
#if CONFIG_TFN_UPDATER
    case R_UPDATE:
#endif
    case R_TEMP:
    case R_MEM:
    case R_NOTIFY:
    case R_STANDBY:
    case R_PUB:
    case R_POOL:
    case R_STORE:
        row_open(r, y, cy, buf, sizeof(buf));
        break;
    case R_TILT:
        gfx_text(TEXT_X, y + 6, "TILT TEST", 2, set_c_text);
        gfx_text(TEXT_X, cy + 10, "TAP: THIS POSITION", 1, set_c_dim);
        gfx_text(TEXT_X, cy + 22, "IS LEVEL", 1, set_c_dim);
        tilt_ctl(cy + CTL_H / 2);
        break;
    case R_TCAL:
        gfx_text(TEXT_X, y + 6, "TILT CALIB.", 2, set_c_text);
        gfx_text(TEXT_X, cy + 10, imu_accel_cal_on() ? "ON" : "OFF", 1, set_c_dim);
        button(RIGHT_X, cy, RIGHT_W, CTL_H, "OPEN", 2, set_active == CTRL_TCAL, false);
        break;
    case R_TOUCH: {
        float tm[6];
        gfx_text(TEXT_X, y + 6, "TOUCH TEST", 2, set_c_text);
        gfx_text(TEXT_X, cy + 10, input_touch_cal_get(tm) ? "CALIBRATED" : "NOT CALIBRATED", 1, set_c_dim);
        button(RIGHT_X, cy, RIGHT_W, CTL_H, "OPEN", 2, set_active == CTRL_TOUCH, false);
        break;
    }
    case R_ASCALE:
        gfx_text(TEXT_X, y + 6, "TILT SCALE", 2, set_c_text);
        snprintf(buf, sizeof(buf), "SENSOR %.2f G", (double)imu_raw_g());
        note(y, buf, set_c_dim);
        ascale_ctl(y, cy);
        break;
    default:
        ROW_DEFAULT(r, y, cy, buf, sizeof(buf));
        break;
    }
}
#endif

#if BOARD_ROUND
// The round list: the icon and the name of the category above the first row (they scroll with it), and the place in
// the list as a dot on a short arc at the right rim.
static void list_round_head(void)
{
    const int top = SET_LIST_Y - (int)lroundf(set_scroll), is = SR(64);
    if (top > 0) {
        set_cat_icon(set_cat, SCR_W / 2 - is / 2, top - SR(150), is);
        ui_text_c(&KF_BIG, SCR_W / 2, top - SR(44), set_cat_name(set_cat), theme_glass() ? set_c_text : set_c_accent);
        ui_text_c(&KF_LABEL, SCR_W / 2, top - SR(16), "SWIPE RIGHT: BACK", set_c_dim);
    }
    if (MAX_SCROLL <= 0) {
        return;
    }
    const float span = 56.0f, rr = SCR_W / 2 - SR(10), f = tfn_clampf(set_scroll / (float)MAX_SCROLL, 0, 1);
    for (float deg = -span / 2; deg <= span / 2; deg += 1.5f) {
        const float rad = deg * 0.0174533f;
        gfx_fill_rect(SCR_W / 2 + (int)(fcos(rad) * rr), SCR_H / 2 + (int)(fsin(rad) * rr), 2, 2, set_c_line);
    }
    const float rad = (-span / 2 + span * f) * 0.0174533f;
    ui_circle(SCR_W / 2 + (int)(fcos(rad) * rr), SCR_H / 2 + (int)(fsin(rad) * rr), SR(6), set_c_accent, 255);
}
#endif

#if CONFIG_TFN_THEMES
// THEME (CONFIG_TFN_THEMES): the name, the line, the button of the theme now; the other rows: draw_row
static void draw_row_theme(int i, int64_t now)
{
    const int y = set_row_y(i), cy = y + CTL_Y;
    if (set_rows[i] != R_THEME) {
        draw_row(i, now);
        return;
    }
    if (y + ROW_H < 0 || y >= SCR_H) {
        return;
    }
    row_card(i, y);
#if SET_WIDE
    row_text(y, "THEME", "THE LOOK OF THE SYSTEM SCREENS", set_c_dim, SUB_R);
#else
    gfx_text(TEXT_X, y + 6, "THEME", 2, set_c_text);
    gfx_text(TEXT_X, cy + 10, "THE LOOK OF THE", 1, set_c_dim);
    gfx_text(TEXT_X, cy + 22, "SYSTEM SCREENS", 1, set_c_dim);
#endif
    button(RIGHT_X, cy, RIGHT_W, CTL_H, theme_name(theme_id()), 1, set_active == CTRL_THEME, theme_glass());
}
#define DRAW_ROW draw_row_theme
#else
#define DRAW_ROW draw_row
#endif

#if CONFIG_TFN_IOS_LINK
// IPHONE (CONFIG_TFN_IOS_LINK): ON / OFF and the state of the link; then PAIR IPHONE (it opens the pairing) or, with an
// iPhone paired, FORGET IPHONE (two taps); the other rows: DRAW_ROW
static void draw_row_ios(int i, int64_t now)
{
    const int y = set_row_y(i), cy = y + CTL_Y, r = set_rows[i];
    if (r != R_IOS && r != R_IOSFG) {
        DRAW_ROW(i, now);
        return;
    }
    if (y + ROW_H < 0 || y >= SCR_H) {
        return;
    }
    ios_status_t st;
    ios_link_status(&st);
    ROW_CARD(i, y);
    const char *l1, *l2;
    char l2_buf[48];
    if (r == R_IOS) {
        l1 = st.state == IOS_OFF ? "OFF: NO LINK" : st.state == IOS_READY ? "ON: CONNECTED" : "ON: NOTICES, MUSIC,";
        l2 = st.state == IOS_OFF     ? "TO THE PHONE"
             : st.state == IOS_READY ? "NOTICES, MUSIC, TIME"
                                     : "TIME OF THE PHONE";
    } else if (st.paired) {
        l1 = st.peer[0] ? st.peer : "AN IPHONE IS PAIRED";
        l2 = "TAP TWICE: THE BOND GOES";
    } else {
        l1 = st.pairing ? "IPHONE: SETTINGS," : "NO IPHONE PAIRED";
        snprintf(l2_buf, sizeof l2_buf, "BLUETOOTH, %s", st.name);
        l2 = st.pairing ? l2_buf : "TAP, THEN USE THE IPHONE";
    }
    const char *name = r == R_IOS ? "IPHONE" : st.paired ? "FORGET IPHONE" : "PAIR IPHONE";
#if SET_WIDE
    char sub[64];
    snprintf(sub, sizeof sub, "%s %s", l1, l2);
    row_text(y, name, sub, set_c_dim, SUB_R);
#else
    gfx_text(TEXT_X, y + 6, name, 2, set_c_text);
    gfx_text(TEXT_X, cy + 10, l1, 1, st.state == IOS_READY && r == R_IOS ? THEME_SETUP_OK : set_c_dim);
    gfx_text(TEXT_X, cy + 22, l2, 1, set_c_dim);
#endif
    if (r == R_IOS) {
        toggle(cy, ios_link_enabled(), set_active == CTRL_IOS);
        return;
    }
    const bool armed = esp_timer_get_time() / 1000 - set_ios_fg_arm < 3000;
    button(RIGHT_X, cy, RIGHT_W, CTL_H,
           !st.paired ? (st.pairing ? "OPEN" : "PAIR")
           : armed    ? "SURE?"
                      : "FORGET",
           1, set_active == CTRL_IOSFG || armed, st.pairing);
}
#undef DRAW_ROW
#define DRAW_ROW draw_row_ios
#endif

// THE ROWS OF CLOCK (their texts: set_clock_row() of app_settings_clock.c): the name, the value now and a note, a
// switch or a button; the other rows: DRAW_ROW
static void draw_row_clock(int i, int64_t now)
{
    const int y = set_row_y(i), cy = y + CTL_Y, r = set_rows[i];
    const char *name, *btn;
    char l1[40], l2[40];
    bool on;
    if (r >= R_CAT0 || !set_clock_row(r, &name, l1, l2, (int)sizeof l1, &btn, &on)) {
        DRAW_ROW(i, now);
        return;
    }
    if (y + ROW_H < 0 || y >= SCR_H) {
        return;
    }
    ROW_CARD(i, y);
#if SET_WIDE
    char sub[84];
    snprintf(sub, sizeof sub, "%s  %s", l1, l2);
    row_text(y, name, sub, set_c_dim, SUB_R);
#else
    gfx_text(TEXT_X, y + 6, name, 2, set_c_text);
    gfx_text(TEXT_X, cy + 10, l1, 1, set_c_text);
    gfx_text(TEXT_X, cy + 22, l2, 1, set_c_dim);
#endif
    const bool hot = set_active == CTRL_CTIME + (r - R_CTIME);
    if (btn) {
        button(RIGHT_X, cy, RIGHT_W, CTL_H, btn, 1, hot, false);
    } else {
        toggle(cy, on, hot);
    }
}
#undef DRAW_ROW
#define DRAW_ROW draw_row_clock

// THE CATEGORY ROWS (the first level of a board with no round panel: the icon, the name, what is in it) and DIAL
// GESTURES (CONFIG_TFN_DIAL); the other rows: DRAW_ROW
static int s_room;  // (row_cat: the width of a line of text)
static bool line_fits(const char *s)
{
    return gfx_text_width(s, 1) <= s_room;
}
static void row_cat(int i, int y)
{
    const int c = set_rows[i] - R_CAT0, is = ROW_H - 16, tx = TEXT_X + is + 10;
    char a[160];
    set_cat_about(c, a, sizeof a);
    s_room = LIST_X + LIST_W - 26 - tx;
    set_cat_icon(c, TEXT_X, y + (ROW_H - 4 - is) / 2, is);
    gfx_text(LIST_X + LIST_W - 22, y + (ROW_H - 4) / 2 - 7, ">", 2, set_c_accent);
#if SET_WIDE
    set_words_fit(a, line_fits);
    gfx_text(tx, y + 12, set_cat_name(c), 2, set_c_text);
    gfx_text(tx, y + 32, a, 1, set_c_dim);
#else
    // (the 320 x 240 frame: the words in two lines)
    char *b = set_words_fit(a, line_fits);
    if (b) {
        set_words_fit(b, line_fits);
    }
    gfx_text(tx, y + 8, set_cat_name(c), 2, set_c_text);
    gfx_text(tx, y + 32, a, 1, set_c_dim);
    if (b) {
        gfx_text(tx, y + 44, b, 1, set_c_dim);
    }
#endif
}
#if CONFIG_TFN_DIAL
static void row_dial(int y, int cy)
{
    static const char *const L[DIAL_CHOICES] = {"OFF", "LOW", "NORMAL", "HIGH"};
    const int v = dial_setting();
#if SET_WIDE
    row_text(y, "DIAL GESTURES", "TWIST THE BOARD: TURN. KNOCK: OPEN. TWO KNOCKS: BACK", set_c_dim, SUB_R);
#else
    gfx_text(TEXT_X, y + 6, "DIAL GESTURES", 2, set_c_text);
    gfx_text(TEXT_X, cy + 10, "TWIST: TURN, KNOCK:", 1, set_c_dim);
    gfx_text(TEXT_X, cy + 22, "OPEN, TWO: BACK", 1, set_c_dim);
#endif
    button(RIGHT_X, cy, RIGHT_W, CTL_H, L[v], 1, set_active == CTRL_DIAL, v > 0);
}
#endif
static void draw_row_more(int i, int64_t now)
{
    const int y = set_row_y(i), r = set_rows[i];
#if CONFIG_TFN_DIAL
    const bool dial = r == R_DIAL;
#else
    const bool dial = false;
#endif
    if (r < R_CAT0 && !dial) {
        DRAW_ROW(i, now);
        return;
    }
    if (y + ROW_H < 0 || y >= SCR_H) {
        return;
    }
    if (r >= R_CAT0 && set_active == CTRL_CAT && set_row_y(i) <= set_press_y && set_press_y < y + ROW_H) {
        gfx_fill_rect(LIST_X, y, LIST_W, ROW_H - 4, set_c_box_on);  // (the category under the finger)
    } else {
        ROW_CARD(i, y);
    }
    if (r >= R_CAT0) {
        row_cat(i, y);
        return;
    }
#if CONFIG_TFN_DIAL
    row_dial(y, y + CTL_Y);
#endif
}

// the focus of the wheel: a ring around row i (the round list: always the row in the middle)
static void focus_ring(int i)
{
    const int y = set_row_y(i);
    set_row_box(y);
    if (theme_glass()) {
        theme_glass_ring(LIST_X, y, LIST_W, ROW_H - 6, ROW_H / 5, set_edit ? 6 : 3, set_c_accent, 255);
        return;
    }
    gfx_frame_rect(LIST_X - 3, y - 3, LIST_W + 6, ROW_H + 2, set_edit ? 4 : 2, set_c_accent);
}

void set_list_render(int64_t now)
{
    gfx_fill(THEME_SETUP_BG);
    for (int i = 0; i < set_nrows; i++) {
        set_row_box(set_row_y(i));
        draw_row_more(i, now);
    }
    const int f = set_focus_row();
    if (f >= 0) {
        focus_ring(f);
    }
#if BOARD_ROUND
    if (SET_RND) {
        list_round_head();
        return;
    }
#endif
    set_back_strip(set_active == CTRL_BACK);
    gfx_text(4, 4, set_cat < 0 ? "SETUP" : set_cat_name(set_cat), 1, set_c_accent);
    // the scroll bar (only when the list is longer than the screen)
    if (MAX_SCROLL <= 0) {
        return;
    }
    int track = SCR_H - 8;
    int th = track * SCR_H / (set_nrows * ROW_H);
    float f2 = tfn_clampf(set_scroll / (float)MAX_SCROLL, 0, 1);
    gfx_fill_rect(SBAR_X, 4, 6, track, set_c_card2);
    gfx_fill_rect(SBAR_X, 4 + (int)(f2 * (track - th)), 6, th, set_c_line);
}
