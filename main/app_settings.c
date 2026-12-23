// SETUP (landscape): the categories (app_settings_cats.c: DISPLAY, SOUND, CONNECT, ...), then the rows of one
// category: a list that scrolls up and down (volume, brightness, sound, rotation, screen sleep, WiFi, hotspot, web
// page, tilt test, about...). Drag up or down to scroll (a short drag of about 3 mm goes one row); tap a control to
// change it. BACK (the strip at the left, a swipe to the right, the PWR key, a double knock) goes up one level: a page
// to its category, a category to the categories, the categories to the menu. The wheel (or the dial gestures, dial.h)
// moves the focus row; a push acts on it (VOLUME and BRIGHTNESS: the wheel then changes the value, a push ends it).
// Pages: the WiFi page (scan, password keyboard) and the QR page (join the
// hotspot, open the web page).
// Two layouts: the 640 x 172 bar screen (one line in each row) and the 320 x 240
// CoreS3 screen (two lines in each row: the name, then the controls). A board with
// no IMU does not show the AUTO ROTATE and TILT TEST rows.
// The parts: app_settings_wifi.c (the WiFi and QR pages), app_settings_draw.c (the drawing of the list).

#include "app_settings_priv.h"
#include "theme.h"
#include "esp_log.h"

static const char *TAG = "setup";

// the rows that this board shows (R_*), from the top
uint8_t set_rows[N_ROWS];
int set_nrows;

int set_page;

// the list: the position to draw (px, ks_pos(&s_ks)), the momentum scroll (libs/kscroll), the touch
float set_scroll;
static kscroll_t s_ks;
static bool s_touch, s_drag, s_bar_drag;
static bool s_ksd;  // this touch goes to the scroll (not a slider, not BACK)
static int s_x0, s_y0;
int set_press_y;  // the y of the last touch down (the category row under the finger)
static int64_t s_prev;
int set_active = CTRL_NONE;
static bool s_changed_volume;

// the web password row: the keyboard types into s_wpw (never shown on the list), s_kbd_web = the keyboard is for it
static char s_wpw[WEB_PASS_MAX + 1];
bool set_kbd_web;
#if CONFIG_TFN_DEVICE_PROTECTION
static bool s_kbd_admin;
#endif

static int64_t s_about_at = -1000000;
static bool s_swipe;  // this touch is a swipe to the right (BACK)
static int s_xl;      // the last x of the touch
bool set_edit;
int64_t set_wheel_at = -1000000;
#if BOARD_ROUND
int set_rx, set_rw;  // the box of the row now in the round list (set_row_box)
#endif

uint16_t set_c_text, set_c_dim, set_c_box, set_c_box_on, set_c_accent, set_c_card, set_c_card2, set_c_line;

// ---------------------------------------------------------------- the list

// top of a row on the screen now (i: the place in the list, 0 = the top row)
int set_row_y(int i)
{
    return SET_LIST_Y + i * ROW_H - (int)lroundf(set_scroll) + 2;
}

static int row_at(int y)
{
    int i = (int)floorf((y - SET_LIST_Y + set_scroll - 2) / ROW_H);
    return (i >= 0 && i < set_nrows) ? i : -1;
}

#if BOARD_ROUND
// the round list: the row with its top at y is as wide as the circle at its far edge (no less than SET_ROW_MIN: a
// row near the top or the bottom goes out of the circle a little)
void set_row_box(int y)
{
    const int c = SCR_H / 2, r = SCR_W / 2, y1 = y + ROW_H - 4;
    const int dy = abs(y - c) > abs(y1 - c) ? abs(y - c) : abs(y1 - c);
    const int half = dy < r ? (int)sqrtf((float)(r * r - dy * dy)) : 0;
    const int w = 2 * half - SR(28);
    set_rw = w < SET_ROW_MIN ? SET_ROW_MIN : w > SET_ROW_MAX ? SET_ROW_MAX : w;
    set_rx = (SCR_W - set_rw) / 2;
}
#endif

int set_focus_row(void)
{
    if (set_page != PAGE_MAIN && set_page != PAGE_CATS) {
        return -1;
    }
#if BOARD_ROUND
    if (SET_RND) {
        const int i = (int)lroundf(set_scroll / ROW_H);
        return set_nrows ? (i < 0 ? 0 : i >= set_nrows ? set_nrows - 1 : i) : -1;
    }
#endif
    // (the other boards: the top row, for a while after a step of the wheel)
    return esp_timer_get_time() / 1000 - set_wheel_at < 5000 ? row_at(SET_LIST_Y + ROW_H / 2) : -1;
}

// the control of a VOLUME or BRIGHTNESS row (r) at (x, y): - , the bar, + (y0, h: the band of the controls)
static int ctrl_at_level(int x, int y, int y0, int h, int r)
{
    bool v = r == R_VOLUME;
    if (ui_hit(x, y, MINUS_X - 4, y0, BTN_W + 4, h, 0)) {
        return v ? CTRL_VOL_MINUS : CTRL_BRI_MINUS;
    }
    if (ui_hit(x, y, BAR_X - 4, y0, BAR_W + 8, h, 0)) {
        return v ? CTRL_VOL_BAR : CTRL_BRI_BAR;
    }
    if (ui_hit(x, y, PLUS_X, y0, BTN_W + 4, h, 0)) {
        return v ? CTRL_VOL_PLUS : CTRL_BRI_PLUS;
    }
    return CTRL_NONE;
}

// the control of a row with one wide button at the right (RIGHT_X .. RIGHT_X + RIGHT_W), or CTRL_NONE
static int ctrl_right(int r)
{
    switch (r) {
    case R_SOUND:
        return CTRL_SOUND;
    case R_UISND:
        return CTRL_UISND;
    case R_HAPTIC:
        return CTRL_HAPTIC;
    case R_HAPUI:
        return CTRL_HAPUI;
    case R_USBSND:
        return CTRL_USBSND;
    case R_ROTATE:
        return CTRL_ROTATE;
#if CONFIG_TFN_FREE_ROTATE
    case R_FROT:
        return CTRL_FROT;
#endif
#if BOARD_SCREEN_TURN
    case R_TURN:
        return CTRL_ROTATE;
#endif
#if BOARD_LED_RING
    case R_RING:
        return CTRL_RING;
    case R_GLOW:
        return CTRL_GLOW;
#endif
#if BOARD_WHEEL_RATE
    case R_KNOB:
        return CTRL_KNOB;
#endif
#ifdef CONFIG_TFN_REGION_IL
    case R_LANG:
        return CTRL_LANG;
#endif
#if CONFIG_TFN_THEMES
    case R_THEME:
        return CTRL_THEME;
#endif
#if CONFIG_TFN_IOS_LINK
    case R_IOS:
        return CTRL_IOS;
    case R_IOSFG:
        return CTRL_IOSFG;
#endif
#if CONFIG_TFN_DIAL
    case R_DIAL:
        return CTRL_DIAL;
#endif
    case R_DEV:
        return CTRL_DEV;
    case R_MOVE:
        return CTRL_MOVE;
    case R_SKEY:
        return CTRL_SKEY;
    case R_CHGLIM:
        return CTRL_CHGLIM;
    case R_WIFI:
        return CTRL_WIFI;
    case R_WEB:
        return CTRL_WEB;
    case R_WEBPASS:
        return CTRL_WEBPASS;
    case R_FRIENDS:
        return CTRL_FRIENDS;
    case R_NOTIFY:
        return CTRL_NOTIFY;
    case R_STANDBY:
        return CTRL_STANDBY;
    case R_PUB:
        return CTRL_PUB;
    case R_POOL:
        return CTRL_POOL;
#if CONFIG_TFN_UPDATER
    case R_UPDATE:
        return CTRL_UPDATE;
#endif
    case R_STORE:
        return CTRL_STORE;
    case R_TCAL:
        return CTRL_TCAL;
    case R_TOUCH:
        return CTRL_TOUCH;
    case R_CTIME:
    case R_CDATE:
    case R_CZONE:
    case R_CDST:
    case R_CH24:
    case R_CFACE:
        return CTRL_CTIME + (r - R_CTIME);  // (the rows of CLOCK and their controls are in the same order)
    default:
        return CTRL_NONE;
    }
}

static int ctrl_at(int x, int y)
{
    if (BACK_W > 0 && x < BACK_W + 4) {
        return CTRL_BACK;  // (the round list has no BACK strip)
    }
    int i = row_at(y);
    if (i < 0) {
        return CTRL_NONE;
    }
    int r = set_rows[i];
    int y0 = set_row_y(i) + CTL_Y - 4, h = CTL_H + 8;
    if (y < set_row_y(i) || y >= set_row_y(i) + ROW_H - 4) {
        return CTRL_NONE;  // the gap between rows
    }
    if (r >= R_CAT0) {
        return CTRL_CAT;  // (a category: all its row)
    }
    set_row_box(set_row_y(i));
    if (ctrl_right(r) != CTRL_NONE) {
        return ui_hit(x, y, RIGHT_X, y0, RIGHT_W, h, 0) ? ctrl_right(r) : CTRL_NONE;
    }
    switch (r) {
    case R_VOLUME:
    case R_BRIGHT:
        return ctrl_at_level(x, y, y0, h, r);
    case R_SLEEP:
        if (ui_hit(x, y, SLP_PREV_X, y0, SLP_NEXT_X - SLP_PREV_X, h, 0)) {
            return CTRL_SLEEP_PREV;
        }
        if (ui_hit(x, y, SLP_NEXT_X, y0, SLP_NEXT_W, h, 0)) {
            return CTRL_SLEEP_NEXT;
        }
        break;
    case R_POWER:
        if (ui_hit(x, y, SLP_PREV_X, y0, SLP_NEXT_X - SLP_PREV_X, h, 0)) {
            return CTRL_PWOFF_PREV;
        }
        if (ui_hit(x, y, SLP_NEXT_X, y0, SLP_NEXT_W, h, 0)) {
            return CTRL_PWOFF_NEXT;
        }
        break;
    case R_DEEP:
        if (ui_hit(x, y, SLP_PREV_X, y0, SLP_NEXT_X - SLP_PREV_X, h, 0)) {
            return CTRL_DEEP_PREV;
        }
        if (ui_hit(x, y, SLP_NEXT_X, y0, SLP_NEXT_W, h, 0)) {
            return CTRL_DEEP_NEXT;
        }
        break;
    case R_HOTSPOT:
        if (ui_hit(x, y, HS_PREV_X, y0, BTN_W + 2, h, 0)) {
            return CTRL_HS_PREV;
        }
        if (ui_hit(x, y, HS_NEXT_X, y0, BTN_W + 2, h, 0)) {
            return CTRL_HS_NEXT;
        }
        if (ui_hit(x, y, RIGHT_X, y0, RIGHT_W, h, 0)) {
            return CTRL_HS_START;
        }
#if SET_WIDE
        if (ui_hit(x, y, HSQR_X, set_row_y(i) + HSQR_Y, HSQR_W, HSQR_H, 0) && wifi_hotspot_on()) {
            return CTRL_HS_QR;
        }
#endif
        // (320 x 240: the name line is too low for a finger. QR CODE of WEB PAGE opens the same page.)
        break;
    case R_TILT:
        if (ui_hit(x, y, TEXT_X - 8, set_row_y(i), TILT_CX + TILT_R + 8 - TEXT_X, ROW_H - 4, 0)) {
            return CTRL_TILT;
        }
        break;
    case R_ASCALE:
        if (ui_hit(x, y, MINUS_X - 4, y0, BTN_W + 4, h, 0)) {
            return CTRL_AS_MINUS;
        }
        if (ui_hit(x, y, BAR_X - 4, y0, BAR_W + 8, h, 0)) {
            return CTRL_AS_MODE;
        }
        if (ui_hit(x, y, PLUS_X, y0, BTN_W + 4, h, 0)) {
            return CTRL_AS_PLUS;
        }
        break;
    default:
        break;
    }
    return CTRL_NONE;
}

static void set_volume(int v)
{
    if (v < 0) {
        v = 0;
    }
    if (v > AUDIO_VOL_MAX) {
        v = AUDIO_VOL_MAX;  // (over 100: the boost of the mix, audio_set_volume)
    }
    g_settings.volume = (uint8_t)v;
    audio_set_volume(v);
    led_ring_arc(v, 100);
    s_changed_volume = true;
}

static void set_brightness(int v)
{
    if (v < 10) {
        v = 10;
    }
    if (v > 255) {
        v = 255;
    }
    g_settings.brightness = (uint8_t)v;
    board_backlight((uint8_t)v);
}

static void bar_drag(int ctrl, int x)
{
    int f = x - BAR_X;
    if (f < 0) {
        f = 0;
    }
    if (f > BAR_W) {
        f = BAR_W;
    }
    if (ctrl == CTRL_VOL_BAR) {
        set_volume(f * AUDIO_VOL_MAX / BAR_W);
    } else {
        set_brightness(10 + f * 245 / BAR_W);
    }
}

static void open_wifi_page(void)
{
    set_page = PAGE_WIFI;
    set_wfocus = -1;
    wifi_start();
    // the page opens on the state of the saved network (its address, DISCONNECT / CONNECT, AUTO); the list of
    // networks comes with SCAN. With no saved network: the scan at once.
    set_nlist = 0;
    set_list_top = 0;
    set_list_on = !wifi_saved() && wifi_state() != WIFI_CONNECTED;
    if (set_list_on) {
        wifi_scan();
    }
}

// the answer of the question of the DEVELOPER MODE (1 = TURN ON: a finger on the panel, sysui_ask_finger)
static void dev_answer(int a)
{
    if (a == 1) {
        tfn_set_dev_mode(true);
        sfx_ui(SFX_CLICK);
    }
}

// the colours of the pages (the theme now)
static void set_colours(void)
{
    set_c_text = THEME_SETUP_TEXT;
    set_c_dim = THEME_SETUP_TEXT_DIM;
    set_c_box = THEME_SETUP_BOX;
    set_c_box_on = THEME_SETUP_BOX_ON;
    set_c_accent = THEME_SETUP_ACCENT;
    set_c_card = THEME_SETUP_CARD;
    set_c_card2 = THEME_SETUP_CARD2;
    set_c_line = THEME_SETUP_LINE;
}

#if CONFIG_TFN_THEMES
// THEME: the next theme, at once (the colours of SETUP too)
static void do_ctrl_theme(void)
{
    theme_set((theme_id_t)((theme_id() + 1) % THEME_N));
    set_colours();
    led_ring_refresh();
    sfx_ui(SFX_CLICK);
}
#endif

// DEVELOPER MODE (on / off), or ADMIN ACCESS of a protected build (lock, or the keyboard for the web password). ON is a
// consent (an app with no signature runs native code with each permission class of its own manifest): a question, and
// only a tap by a finger on the panel turns it on (the rule of input.h; a tap of the web or of the console does not).
// OFF acts at once (the safe way).
static void do_ctrl_dev(void)
{
#if CONFIG_TFN_DEVICE_PROTECTION
    if (GUARD_BUILD) {
        if (device_guard_local_admin()) {
            device_guard_local_lock();
            sysui_message("ADMIN ACCESS LOCKED", 3);
        } else {
            memset(s_wpw, 0, sizeof s_wpw);
            s_kbd_admin = true;
            set_kbd_web = false;
            kbd_open("ADMIN: YOUR WEB PASSWORD", s_wpw, sizeof s_wpw, true);
            set_page = PAGE_KBD;
        }
        return;
    }
#endif
    if (tfn_dev_mode()) {
        tfn_set_dev_mode(false);
        sfx_ui(SFX_CLICK);
        return;
    }
    sysui_ask("TURN ON THE DEVELOPER MODE?", "APPS WITH NO SIGNATURE CAN RUN", "TURN ON", "NO", 20, dev_answer);
    sysui_ask_closable();
    sysui_ask_finger();
    sfx_ui(SFX_TICK);
}

// WEB PASSWORD: the keyboard for a new web password (a protected build: only with the admin access)
static void do_ctrl_webpass(void)
{
    if (GUARD_BUILD && !device_guard_local_admin()) {
        sysui_message("UNLOCK ADMIN ACCESS FIRST", 4);
        return;
    }
    // the web password (web_auth.h): a new one, or an empty text = no password. The keyboard hides it (SHOW)
    s_wpw[0] = 0;
    kbd_open(GUARD_BUILD     ? "NEW ADMIN / WEB PASSWORD"
             : web_auth_on() ? "NEW WEB PASSWORD (EMPTY: NONE)"
                             : "WEB PASSWORD (4 OR MORE)",
             s_wpw, sizeof s_wpw, true);
    kbd_set_ok_question(web_auth_on() ? "CHANGE THE WEB PASSWORD?" : "SET THE WEB PASSWORD?");
    set_kbd_web = true;
    set_page = PAGE_KBD;
    sfx_ui(SFX_CLICK);
}

// STORE SOURCE: the next source (AUTO, MANAGER, STATIC). The URL of the static store stays as it is (an own URL
// stays; the default URL stays the default of the build).
static void do_ctrl_store(void)
{
    if (GUARD_BUILD && !device_guard_local_admin()) {
        sysui_message("UNLOCK ADMIN ACCESS FIRST", 4);
        return;
    }
    const char *u = tfn_sstore_url();
    char url[TFN_SS_URL], msg[64];
    snprintf(url, sizeof url, "%s", strcmp(u, TFN_STATIC_STORE_URL) ? u : "");
    if (tfn_sstore_set((tfn_sstore_mode() + 1) % (TFN_SS_STATIC + 1), url, msg, sizeof msg)) {
        sfx_ui(SFX_CLICK);
    } else {
        sfx_play(SFX_BUMP);
        sysui_message("THE STORE SOURCE IS NOT SAVED", 4);
    }
}

// the controls that open a page of SETUP: FRIENDS, NOTIFICATIONS, TRUSTED PUBLISHERS, POOL, the two calibrations.
// false = c is not one of them.
static bool do_ctrl_page(int c)
{
    switch (c) {
    case CTRL_FRIENDS:
    case CTRL_POOL:
        if (GUARD_BUILD && !device_guard_local_admin()) {
            sysui_message("UNLOCK ADMIN ACCESS FIRST", 4);
            return true;
        }
        if (c == CTRL_FRIENDS) {
            friends_page_open();
            set_page = PAGE_FRIENDS;
        } else {
            pool_page_open();
            set_page = PAGE_POOL;
        }
        break;
    case CTRL_NOTIFY:
        notify_page_open();
        set_page = PAGE_NOTIFY;
        break;
    case CTRL_STANDBY:
        standby_page_open();
        set_page = PAGE_STANDBY;
        break;
#if CONFIG_TFN_UPDATER
    case CTRL_UPDATE:
        updater_page_open();
        set_page = PAGE_UPDATE;
        break;
#endif
    case CTRL_PUB:
        tfn_pub_page_open();
        set_page = PAGE_PUB;
        break;
    case CTRL_TCAL:
        calib_tilt_open();
        set_page = PAGE_CALIB;
        break;
    case CTRL_TOUCH:
        calib_touch_open();
        set_page = PAGE_CALIB;
        break;
    default:
        return false;
    }
    sfx_ui(SFX_CLICK);
    return true;
}

#if CONFIG_TFN_IOS_LINK
int64_t set_ios_fg_arm;  // FORGET IPHONE: the time of the first tap (the second tap in 3 s forgets)
// IPHONE: ON / OFF; PAIR IPHONE: one tap; FORGET IPHONE: two taps (true: c was one of them)
static bool do_ctrl_ios(int c)
{
    if (c == CTRL_IOS) {
        ios_link_set_enabled(!ios_link_enabled());
        sfx_ui(SFX_CLICK);
        return true;
    }
    if (c != CTRL_IOSFG) {
        return false;
    }
    ios_status_t st;
    ios_link_status(&st);
    if (!st.paired) {
        if (ios_link_enabled()) {
            ios_link_pair();
        } else {
            ios_link_set_enabled(true);  // (it opens the pairing too)
        }
        sfx_ui(SFX_CLICK);
        return true;
    }
    const int64_t now = esp_timer_get_time() / 1000;
    if (now - set_ios_fg_arm > 3000) {
        set_ios_fg_arm = now;
        sfx_ui(SFX_CLICK);
        return true;
    }
    set_ios_fg_arm = 0;
    ios_link_forget();
    sfx_ui(SFX_BACK);
    sysui_message("IPHONE FORGOTTEN. ON THE IPHONE: FORGET THIS DEVICE", 4);
    return true;
}
#else
#define do_ctrl_ios(c) false
#endif

// the < and > of the sleep and power choices, the ring of lights and the knob (true: c was one of them)
static bool do_ctrl_power(int c)
{
#if BOARD_LED_RING
    if (c == CTRL_RING) {  // RING LIGHT: the next light; the ring shows it
        led_ring_set_level((led_ring_level() + 1) % 4);
        led_ring_arc(1, 1);
        sfx_ui(SFX_CLICK);
        return true;
    }
    if (c == CTRL_GLOW) {
        led_ring_set_glow(!led_ring_glow());
        sfx_ui(SFX_CLICK);
        return true;
    }
#endif
#if BOARD_WHEEL_RATE
    if (c == CTRL_KNOB) {  // KNOB SPEED: the next one
        input_wheel_set_rate((input_wheel_rate() + 1) % KNOB_RATES);
        sfx_ui(SFX_CLICK);
        return true;
    }
#endif
    switch (c) {
    case CTRL_SLEEP_PREV:
        g_settings.sleep = (uint8_t)((g_settings.sleep + SLEEP_CHOICES - 1) % SLEEP_CHOICES);
        break;
    case CTRL_SLEEP_NEXT:
        g_settings.sleep = (uint8_t)((g_settings.sleep + 1) % SLEEP_CHOICES);
        break;
    case CTRL_PWOFF_PREV:
        power_set_off_choice((power_off_choice() + POWER_OFF_CHOICES - 1) % POWER_OFF_CHOICES);
        break;
    case CTRL_PWOFF_NEXT:
        power_set_off_choice((power_off_choice() + 1) % POWER_OFF_CHOICES);
        break;
    case CTRL_DEEP_PREV:
        power_set_deep_choice((power_deep_choice() + POWER_DEEP_CHOICES - 1) % POWER_DEEP_CHOICES);
        break;
    case CTRL_DEEP_NEXT:
        power_set_deep_choice((power_deep_choice() + 1) % POWER_DEEP_CHOICES);
        break;
    default:
        return false;
    }
    sfx_ui(SFX_CLICK);
    return true;
}

// AUTO ROTATE on / off; a board with no motion sensor: ORIENTATION, 90 degrees more
static void do_ctrl_rotate(void)
{
#if BOARD_SCREEN_TURN
    board_screen_turn_set((board_screen_turn() + 1) % 4);
    led_ring_refresh();
#else
    g_settings.auto_rotate = !g_settings.auto_rotate;
#endif
    sfx_ui(SFX_CLICK);
}

static void do_ctrl(int c)
{
    if (c >= CTRL_CTIME && c <= CTRL_CFACE) {
        set_clock_ctrl(c);  // (CLOCK: the rows of app_settings_clock.c)
        return;
    }
    if (do_ctrl_page(c) || do_ctrl_power(c) || do_ctrl_ios(c)) {
        settings_save();
        return;
    }
    switch (c) {
    case CTRL_BACK:
        sfx_ui(SFX_BACK);
        if (!settings_back()) {
            app_open(&app_menu);
        }
        return;
#if CONFIG_TFN_DIAL
    case CTRL_DIAL:  // DIAL GESTURES: OFF, LOW, NORMAL, HIGH
        dial_set_setting((dial_setting() + 1) % DIAL_CHOICES);
        sfx_ui(SFX_CLICK);
        return;
#endif
    case CTRL_VOL_MINUS:
        set_volume(g_settings.volume - 10);
        break;
    case CTRL_VOL_PLUS:
        set_volume(g_settings.volume + 10);
        break;
    case CTRL_BRI_MINUS:
        set_brightness(g_settings.brightness - 25);
        sfx_ui(SFX_CLICK);
        break;
    case CTRL_BRI_PLUS:
        set_brightness(g_settings.brightness + 25);
        sfx_ui(SFX_CLICK);
        break;
    case CTRL_SOUND:
        g_settings.mute = !g_settings.mute;
        audio_set_mute(g_settings.mute);
        sfx_ui(SFX_CLICK);
        break;
    case CTRL_UISND:  // UI SOUNDS: the ticks and the clicks of the menus
        audio_set_ui_sounds(!audio_ui_sounds());
        sfx_ui(SFX_CLICK);
        break;
    case CTRL_HAPTIC:  // VIBRATION: the next strength; the motor shows it
        haptic_set_level((haptic_level() + 1) % 4);
        haptic_play(HAPTIC_SUCCESS);
        break;
    case CTRL_HAPUI:  // TOUCH VIBRATION: the ticks of the UI
        haptic_set_ui(!haptic_ui_on());
        sfx_ui(SFX_CLICK);
        break;
    case CTRL_USBSND:  // SOUND TO USB: the board as a USB sound input for a computer
        usb_audio_set_mode(usb_phones_supported() ? (usb_audio_mode() + 1) % 3 : usb_audio_mode() ? 0 : 1);
        sfx_ui(SFX_CLICK);
        break;
    case CTRL_ROTATE:
        do_ctrl_rotate();
        break;
#if CONFIG_TFN_FREE_ROTATE
    case CTRL_FROT:  // ROTATE: the next mode of the free turn
        rot_set_mode((rot_mode_saved() + 1) % ROT_MODES);
        sfx_ui(SFX_CLICK);
        break;
#endif
    case CTRL_LANG:  // APP LANGUAGE: all apps (each app can then set its own in its panel)
        settings_lang_all_set(settings_lang_all() == 0 ? 1 : 0);
        sfx_ui(SFX_CLICK);
        break;
#if CONFIG_TFN_THEMES
    case CTRL_THEME:
        do_ctrl_theme();
        break;
#endif
    case CTRL_MOVE:  // WAKE ON MOVE (main.c check_motion): OFF = only a touch or a key lights the screen
        store_set("wake_mv", store_get("wake_mv", 1) ? 0 : 1);
        sfx_ui(SFX_CLICK);
        break;
    case CTRL_SKEY:  // SCREEN KEY (main.c screen_key): ON = a short press of the key turns the screen off
        store_set("scr_key", settings_screen_key() ? 0 : 1);
        sfx_ui(SFX_CLICK);
        break;
    case CTRL_CHGLIM:  // CHARGE LIMIT: the next of 80 / 90 / 100 %, on the charger at once
        power_set_charge_limit((power_charge_limit() + 1) % POWER_CHG_CHOICES);
        sfx_ui(SFX_CLICK);
        break;
    case CTRL_DEV:  // TFN OS: app files with no signature can run
        do_ctrl_dev();
        break;
    case CTRL_WIFI:
        open_wifi_page();
        sfx_ui(SFX_CLICK);
        break;
    case CTRL_HS_PREV:
        wifi_hotspot_set_mode((hotspot_mode_t)((wifi_hotspot_mode() + HOTSPOT_MODES - 1) % HOTSPOT_MODES));
        sfx_ui(SFX_CLICK);
        break;
    case CTRL_HS_NEXT:
        wifi_hotspot_set_mode((hotspot_mode_t)((wifi_hotspot_mode() + 1) % HOTSPOT_MODES));
        sfx_ui(SFX_CLICK);
        break;
    case CTRL_HS_START:
        if (wifi_hotspot_on()) {
            wifi_hotspot_stop();
        } else {
            wifi_hotspot_start();
        }
        sfx_play(SFX_SWITCH);
        break;
    case CTRL_HS_QR:
        set_page = PAGE_QR;
        sfx_ui(SFX_CLICK);
        break;
    case CTRL_WEB:
        // with no web page now, this button starts the hotspot first
        if (!wifi_web_ip()) {
            wifi_hotspot_start();
        }
        set_page = PAGE_QR;
        sfx_ui(SFX_CLICK);
        break;
    case CTRL_WEBPASS:
        do_ctrl_webpass();
        break;
    case CTRL_STORE:
        do_ctrl_store();
        break;
    case CTRL_TILT:
        imu_set_level();
        sfx_ui(SFX_CLICK);
        break;
    case CTRL_AS_MINUS:
    case CTRL_AS_PLUS:
        // a manual scale, from the scale now in use, in steps of 0.01
        imu_set_accel_scale(imu_accel_scale() + (c == CTRL_AS_PLUS ? 0.01f : -0.01f));
        sfx_ui(SFX_CLICK);
        break;
    case CTRL_AS_MODE:
        // AUTO -> MANUAL at the scale now in use; MANUAL -> AUTO
        imu_set_accel_scale(imu_accel_scale_auto() ? imu_accel_scale() : 0);
        sfx_ui(SFX_CLICK);
        break;
    default:
        return;
    }
    settings_save();
}

// the list goes to the place of row i (the round list: row i in the middle)
static void list_jump(int i)
{
    ks_init(&s_ks, SET_LIST_B - SET_LIST_Y, 0);
#if BOARD_ROUND
    if (SET_RND) {
        ks_set_snap(&s_ks, (float)ROW_H);  // (a row stops in the middle: the focus)
    }
#endif
    ks_set_max(&s_ks, (float)(MAX_SCROLL > 0 ? MAX_SCROLL : 0));
    const float p = (float)(i * ROW_H);
    ks_jump(&s_ks, p < MAX_SCROLL ? p : (float)(MAX_SCROLL > 0 ? MAX_SCROLL : 0));
    set_scroll = ks_pos(&s_ks);
    set_edit = false;
}

// the first level: the categories (the list of a board with no round panel shows the category of before)
static void show_cats(void)
{
    const int was = set_cat;
    ESP_LOGI(TAG, "the categories");
    set_cats_show();
    set_cats_focus(was);
    int at = 0;
    for (int i = 0; i < set_nrows; i++) {
        at = set_rows[i] == R_CAT0 + was ? i : at;
    }
    list_jump(at);
}

static void open_cat(int c)
{
    ESP_LOGI(TAG, "category %s", set_cat_name(c));
    set_cat_open(c);
    list_jump(0);
    sfx_ui(SFX_CLICK);
}

// a page of SETUP closes: the category list (NOTIFICATIONS, a page of its own: the categories)
static void page_done(void)
{
    if (set_cat == SC_NOTIFY || set_cat < 0) {
        show_cats();
    } else {
        set_page = PAGE_MAIN;
    }
}

static void kbd_done(int r);

bool settings_back(void)
{
    switch (set_page) {
    case PAGE_CATS:
        return false;
    case PAGE_MAIN:
        show_cats();
        return true;
    case PAGE_KBD:
        kbd_done(KBD_CANCEL);
        return true;
    case PAGE_ASK:
        set_ask_answer(0);  // (NO: the page of the question)
        return true;
    case PAGE_SAVED:
        set_page = PAGE_WIFI;
        return true;
    case PAGE_POOL:
        pool_page_leave();
        break;
    case PAGE_FRIENDS:
        friends_page_leave();
        break;
    default:
        break;
    }
    page_done();
    return true;
}

static void list_input(const input_event_t *ev)
{
    switch (ev->kind) {
    case IN_DOWN:
        s_touch = true;
        s_drag = false;
        s_swipe = false;
        set_edit = false;  // (a touch ends the change of a value by the wheel)
        s_x0 = s_xl = ev->x;
        s_y0 = set_press_y = ev->y;
        set_active = ctrl_at(ev->x, ev->y);
        s_bar_drag = set_active == CTRL_VOL_BAR || set_active == CTRL_BRI_BAR;
        if (s_bar_drag) {
            bar_drag(set_active, ev->x);
        }
        // the touch goes to the scroll (a touch that stops a glide lights no row and gives no tap)
        s_ksd = !s_bar_drag && set_active != CTRL_BACK;
        if (s_ksd && ks_down(&s_ks, ev->y, ev->t_ms)) {
            set_active = CTRL_NONE;
        }
        break;
    case IN_MOVE:
        if (s_bar_drag) {
            bar_drag(set_active, ev->x);
            break;
        }
        s_xl = ev->x;
        if (!s_drag && !s_swipe && ev->x - s_x0 > 3 * DRAG_PX && ev->x - s_x0 > 2 * abs(ev->y - s_y0)) {
            s_swipe = true;  // a swipe to the right: BACK at the lift
            input_tap_cancel();
            set_active = CTRL_NONE;
        }
        if (s_swipe) {
            break;
        }
        if (s_ksd && ks_move(&s_ks, ev->y, ev->t_ms)) {
            s_drag = true;
            input_tap_cancel();  // (a scroll: no tap on a row at the lift)
            set_active = CTRL_NONE;
        }
        if (s_drag) {
            set_scroll = ks_pos(&s_ks);
        } else if (abs(ev->x - s_x0) > DRAG_PX || abs(ev->y - s_y0) > DRAG_PX) {
            set_active = ctrl_at(ev->x, ev->y) == set_active ? set_active : CTRL_NONE;
        }
        break;
    case IN_UP:
        s_touch = false;
        if (s_ksd) {
            ks_up(&s_ks, ev->t_ms);
        }
        if (s_swipe && s_xl - s_x0 > 8 * DRAG_PX && set_page == PAGE_MAIN) {
            sfx_ui(SFX_BACK);
            settings_back();
        }
        s_swipe = false;
        if (s_changed_volume) {
            sfx_play(SFX_COIN);  // hear the new volume (the full level: not a UI sound)
            s_changed_volume = false;
        }
        if (s_bar_drag) {
            settings_save();
        }
        s_drag = false;
        s_bar_drag = false;
        set_active = CTRL_NONE;
        break;
    case IN_TAP: {
        if (s_ksd && !ks_tap_ok(&s_ks)) {
            break;
        }
        int c = ctrl_at(ev->x, ev->y);
        if (c == CTRL_CAT) {
            open_cat(set_rows[row_at(ev->y)] - R_CAT0);
        } else if (c != CTRL_VOL_BAR && c != CTRL_BRI_BAR) {
            do_ctrl(c);
        }
        break;
    }
    default:
        break;
    }
}

// ---------------------------------------------------------------- app

static void set_init(void)
{
    set_colours();
    // with no IMU, AUTO ROTATE and the TILT TEST have no use
    bool imu = (app_board_caps() & APP_NEEDS_IMU) != 0;
    set_nrows = 0;
    for (int r = 0; r < N_ROWS; r++) {
        if (!imu && (r == R_ROTATE || r == R_TILT || r == R_ASCALE || r == R_TCAL || r == R_MOVE)) {
            continue;
        }
#if CONFIG_TFN_DIAL
        if (!imu && r == R_DIAL) {
            continue;
        }
#endif
#if CONFIG_TFN_FREE_ROTATE
        if (!imu && r == R_FROT) {
            continue;
        }
#endif
        if (BOARD_WHEEL && (r == R_TILT || r == R_ASCALE || r == R_TCAL)) {
            continue;  // (the Watcher: no motion sensor)
        }
        if (GUARD_BUILD && r == R_PUB) {
            continue;  // (a protected build: its own app key, device_guard.h)
        }
        if (!BOARD_HAPTIC && (r == R_HAPTIC || r == R_HAPUI)) {
            continue;  // (no motor)
        }
        if (r == R_CHGLIM && !power_charge_limit_ok()) {
            continue;  // (no charger that can stop early)
        }
        if (BOARD_WHEEL && (r == R_USBSND || r == R_SKEY)) {
            continue;  // (the Watcher: its USB-C goes to a USB-UART
        }
        if (r == R_CFACE && !BOARD_ROUND) {
            continue;  // (the watch faces of CLOCK: a round panel only)
        }
        // converter, not to the chip; the wheel is no screen key)
        set_have[r] = true;
    }
    set_cats_init();
}

static void set_enter(int64_t now)
{
#if CONFIG_TFN_DEVICE_PROTECTION
    s_kbd_admin = set_kbd_web = false;
    memset(s_wpw, 0, sizeof s_wpw);
    memset(set_pass, 0, sizeof set_pass);
#endif
    set_active = CTRL_NONE;
    set_qr_press = CTRL_NONE;
    s_changed_volume = false;
    s_touch = s_drag = s_bar_drag = s_swipe = false;
    set_cat = -1;
    show_cats();  // (the first level; the length of the list: set_update)
#if CONFIG_TFN_UPDATER
    if (!strcmp(app_launch_arg(), "updates")) {  // (the notice of a new firmware)
        set_cat_open(SC_SYSTEM);
        updater_page_open();
        set_page = PAGE_UPDATE;
    }
#endif
    s_ksd = false;
    s_prev = now;
    s_about_at = -1000000;
    imu_set_level();
}

static void set_leave(void)
{
#if CONFIG_TFN_DEVICE_PROTECTION
    s_kbd_admin = set_kbd_web = false;
    memset(s_wpw, 0, sizeof s_wpw);
    memset(set_pass, 0, sizeof set_pass);
#endif
    friends_page_leave();
    if (set_page == PAGE_POOL) {
        pool_page_leave();  // (a JOIN of the screen ends with the screen)
    }
    settings_save();
}

static void kbd_done(int r)
{
#if CONFIG_TFN_DEVICE_PROTECTION
    if (s_kbd_admin) {
        if (r == KBD_OK || r == KBD_CANCEL) {
            bool ok = r == KBD_OK && device_guard_local_unlock(s_wpw);
            memset(s_wpw, 0, sizeof s_wpw);
            s_kbd_admin = false;
            page_done();
            if (r == KBD_OK) {
                sysui_message(ok ? "ADMIN ACCESS: 2 MINUTES" : "PASSWORD REFUSED OR WAIT REQUIRED", 4);
            }
        }
        return;
    }
#endif
    if (set_kbd_web) {  // the web password row
        if (r == KBD_OK) {
            char msg[64];
            if (web_auth_set(s_wpw, msg, sizeof msg)) {
                sfx_play(SFX_COIN);
            } else {
                sfx_play(SFX_BUMP);
            }
            sysui_message(msg, 4);
        }
        if (r == KBD_OK || r == KBD_CANCEL) {
            memset(s_wpw, 0, sizeof s_wpw);
            set_kbd_web = false;
            page_done();
        }
        return;
    }
    if (r == KBD_OK) {
        wifi_connect_try(set_pick, set_pass);
        if (GUARD_BUILD) {
            memset(set_pass, 0, sizeof set_pass);
        }
        set_nlist = 0;
        set_list_on = false;
        set_wfocus = -1;
        set_page = PAGE_WIFI;
    } else if (r == KBD_CANCEL) {
        if (GUARD_BUILD) {
            memset(set_pass, 0, sizeof set_pass);
        }
        set_page = PAGE_WIFI;
    }
}

#if SET_WHEEL
// a push of the wheel on row i: its main control (a category opens; VOLUME and BRIGHTNESS: the wheel changes the
// value until the next push)
static void row_push(int i)
{
    const int r = set_rows[i];
    if (r >= R_CAT0) {
        open_cat(r - R_CAT0);
        return;
    }
    int c = ctrl_right(r);
    switch (r) {
    case R_VOLUME:
    case R_BRIGHT:
        set_edit = !set_edit;
        sfx_ui(set_edit ? SFX_CLICK : SFX_BACK);
        if (!set_edit && s_changed_volume) {
            sfx_play(SFX_COIN);  // hear the new volume
            s_changed_volume = false;
        }
        settings_save();
        return;
    case R_SLEEP:
        c = CTRL_SLEEP_NEXT;
        break;
    case R_POWER:
        c = CTRL_PWOFF_NEXT;
        break;
    case R_DEEP:
        c = CTRL_DEEP_NEXT;
        break;
    case R_HOTSPOT:
        c = CTRL_HS_START;
        break;
    case R_TILT:
        c = CTRL_TILT;
        break;
    case R_ASCALE:
        c = CTRL_AS_MODE;
        break;
    default:
        break;
    }
    if (c != CTRL_NONE) {
        do_ctrl(c);
    }
}

// the wheel on the list: a step moves the focus one row (or changes the value: set_edit), a push acts on the focus
static void wheel_list(int st, int pr)
{
    // (a board with no round panel shows the focus row for 5 s after a step: the first push only shows it)
    const int64_t now = esp_timer_get_time() / 1000;
    const bool shown = SET_RND || now - set_wheel_at < 5000;
    set_wheel_at = now;
    const int f = set_focus_row();
    pr = shown ? pr : 0;
    if (st && set_edit && f >= 0) {
        if (set_rows[f] == R_VOLUME) {
            set_volume(g_settings.volume + 5 * st);
        } else {
            set_brightness(g_settings.brightness + 12 * st);
        }
        sfx_ui(SFX_TICK);
    } else if (st) {
        set_edit = false;
        float g = ks_goal(&s_ks);
        ks_nudge(&s_ks, (float)(st * ROW_H));
        if (ks_goal(&s_ks) != g) {
            sfx_ui(SFX_TICK);
        }
    }
    if (pr && f >= 0) {
        row_push(f);
    }
}

// The wheel (the Watcher; the dial gestures): it moves the categories and the rows of the list, the focus over the
// networks and the keys; a push selects the category, the row, the network or the key in focus. (BACK: a long push of
// the wheel, a double knock: main.c.)
static void wheel_step(int st, int pr)
{
    switch (set_page) {
    case PAGE_CATS:
#if BOARD_ROUND
        if (SET_RND) {
            break;  // (the carousel: set_update)
        }
#endif
        wheel_list(st, pr);
        break;
    case PAGE_MAIN:
        wheel_list(st, pr);
        break;
    case PAGE_WIFI:
        if (st && set_nlist > 0) {
            int f = set_wfocus < 0 ? set_list_top : set_wfocus + st;
            set_wfocus = f < 0 ? 0 : f >= set_nlist ? set_nlist - 1 : f;
            if (set_wfocus < set_list_top) {
                set_list_top = set_wfocus;
            }
            if (set_wfocus >= set_list_top + N_LIST) {
                set_list_top = set_wfocus - N_LIST + 1;
            }
            sfx_ui(SFX_TICK);
        }
        if (pr && set_wfocus >= 0 && set_wfocus < set_nlist) {
            set_wifi_pick(set_wfocus);
        }
        break;
    case PAGE_KBD:
        kbd_done(kbd_wheel(st, pr));
        break;
    case PAGE_SAVED:
        if (st) {
            int top = set_sv_top + st, last = wifi_saved_count() - N_LIST;
            set_sv_top = top > last ? (last > 0 ? last : 0) : top < 0 ? 0 : top;
            sfx_play(SFX_TICK);
        }
        break;
    case PAGE_CZONE:
        if (set_czone_wheel(st, pr)) {
            page_done();
        }
        break;
    case PAGE_ASK:
        if (st) {
            set_ask_focus = set_ask_focus < 0 ? 0 : (set_ask_focus + (st < 0 ? -st : st)) % 2;
            sfx_ui(SFX_TICK);
        }
        if (pr && set_ask_focus >= 0) {
            set_ask_answer(set_ask_focus);
        }
        break;
    default:
        break;
    }
}
#endif

static void set_input(const input_event_t *ev)
{
    switch (set_page) {
    case PAGE_WIFI:
        set_wifi_input(ev);
        return;
    case PAGE_KBD:
        kbd_done(kbd_input(ev));
        return;
    case PAGE_ASK:
        set_ask_input(ev);
        return;
    case PAGE_SAVED:
        set_saved_input(ev);
        return;
    case PAGE_QR:
        set_qr_input(ev);
        return;
    case PAGE_FRIENDS:
        if (friends_page_input(ev, ev->t_ms)) {
            page_done();
        }
        return;
    case PAGE_NOTIFY:
        if (notify_page_input(ev, ev->t_ms)) {
            page_done();
        }
        return;
    case PAGE_STANDBY:
        if (standby_page_input(ev, ev->t_ms)) {
            page_done();
        }
        return;
    case PAGE_PUB:
        if (tfn_pub_page_input(ev, ev->t_ms)) {
            page_done();
        }
        return;
    case PAGE_POOL:
        if (pool_page_input(ev, ev->t_ms)) {
            pool_page_leave();
            page_done();
        }
        return;
    case PAGE_CALIB:
        if (calib_input(ev, ev->t_ms)) {
            page_done();
        }
        return;
#if CONFIG_TFN_UPDATER
    case PAGE_UPDATE:
        if (updater_page_input(ev)) {
            page_done();
        }
        return;
#endif
    case PAGE_CZONE:
        if (set_czone_input(ev)) {
            page_done();
        }
        return;
    case PAGE_CSET:
        if (set_cset_input(ev)) {
            page_done();
        }
        return;
#if BOARD_ROUND
    case PAGE_CATS:
        if (SET_RND) {
            const int c = set_cats_input(ev);
            if (c >= 0) {
                open_cat(c);
            }
            return;
        }
        list_input(ev);
        return;
#endif
    default:
        list_input(ev);
        return;
    }
}

// the wheel (SET_WHEEL) and the glide of the round carousel of the categories (dt: s)
static void set_update_wheel(float dt)
{
#if SET_WHEEL
    const int st = input_wheel(), pr = input_wheel_presses();
#else
    const int st = 0, pr = 0;
#endif
#if BOARD_ROUND
    if (set_page == PAGE_CATS && SET_RND) {
        const int c = set_cats_update(dt, st, pr);
        if (c >= 0) {
            open_cat(c);
        }
        return;
    }
#endif
#if SET_WHEEL
    if (st || pr) {
        wheel_step(st, pr);
    }
#endif
    (void)dt;
    (void)st;
    (void)pr;
}

static void set_update(int64_t now)
{
    const float dt = (float)(now - s_prev) / 1000.0f;
    s_prev = now;
    if (GUARD_BUILD && !device_guard_local_admin() && (set_page == PAGE_FRIENDS || set_page == PAGE_SAVED)) {
        friends_page_leave();
        page_done();
    }
    ks_set_max(&s_ks, (float)(MAX_SCROLL > 0 ? MAX_SCROLL : 0));
    ks_update(&s_ks, now);
    set_scroll = ks_pos(&s_ks);
    set_update_wheel(dt < 0 ? 0 : dt > 0.1f ? 0.1f : dt);
    if (set_page == PAGE_FRIENDS) {
        friends_page_update(now);
    }
    if (set_page == PAGE_NOTIFY) {
        notify_page_update(now);
    }
    if (set_page == PAGE_STANDBY) {
        standby_page_update(now);
    }
    if (set_page == PAGE_PUB) {
        tfn_pub_page_update(now);
    }
    if (set_page == PAGE_POOL) {
        pool_page_update(now);
    }
    if (set_page == PAGE_CALIB) {
        calib_update(now);
    }
    if (set_page == PAGE_CZONE) {
        set_czone_update(now);
    }
#if CONFIG_TFN_UPDATER
    if (set_page == PAGE_UPDATE) {
        updater_page_update(now);
    }
#endif
    if (set_page == PAGE_WIFI && !wifi_scanning()) {
        wifi_ap_t tmp[16];
        int n = wifi_scan_results(tmp, 16);
        if (n > 0 && set_nlist == 0 && set_list_on) {
            memcpy(set_list, tmp, sizeof(tmp));
            set_nlist = n;
        }
    }
    if (now - s_about_at >= 1000) {
        s_about_at = now;
        set_free_int = (uint32_t)heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
        set_free_ps = (uint32_t)heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
        set_free_fs = (uint32_t)(storage_free() / 1024);
        set_chip_c = board_chip_temp();
    }
}

static void set_render(int64_t now)
{
    switch (set_page) {
    case PAGE_WIFI:
        set_wifi_render(now);
        break;
    case PAGE_KBD:
        kbd_render(now);
        break;
    case PAGE_ASK:
        set_ask_render();
        break;
    case PAGE_SAVED:
        set_saved_render();
        break;
    case PAGE_QR:
        set_qr_render(now);
        break;
    case PAGE_FRIENDS:
        friends_page_render(now);
        break;
    case PAGE_NOTIFY:
        notify_page_render(now);
        break;
    case PAGE_STANDBY:
        standby_page_render(now);
        break;
    case PAGE_PUB:
        tfn_pub_page_render(now);
        break;
    case PAGE_POOL:
        pool_page_render(now);
        break;
    case PAGE_CALIB:
        calib_render(now);
        break;
    case PAGE_CZONE:
        set_czone_render();
        break;
#if CONFIG_TFN_UPDATER
    case PAGE_UPDATE:
        updater_page_render();
        break;
#endif
    case PAGE_CSET:
        set_cset_render();
        break;
#if BOARD_ROUND
    case PAGE_CATS:
        if (SET_RND) {
            set_cats_render();
            break;
        }
        set_list_render(now);
        break;
#endif
    default:
        set_list_render(now);
        break;
    }
}

const app_t app_settings = {
        .name = "SETUP",
        .landscape = true,
        .round_fit = !BOARD_ROUND,  // (a round panel: all pages have a round layout)
        .round = BOARD_ROUND ? APP_ROUND_HI : 0,
        .wheel = true,
        .needs = 0,  // a layout for the bar screen and one for 320 x 240
        .init = set_init,
        .enter = set_enter,
        .leave = set_leave,
        .input = set_input,
        .update = set_update,
        .render = set_render,
        .draw_icon = set_icon,
};
