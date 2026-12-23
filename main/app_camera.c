// CAMERA REMOTE: the board is the shutter button of the iPhone. Open the Camera app on the phone; a tap on the big
// button (or a press of the BOOT key) takes the photo, at once or after a countdown of 3 or 10 s. In VIDEO the same
// press starts and stops the video. The key: ble_shutter.h.
// There is no picture of the camera here: iOS gives it to no accessory.
#include <stdio.h>
#include "app.h"
#include "audio.h"
#include "board.h"
#include "kfont.h"
#include "settings.h"
#include "tfn/frame466.h"
#include "ble_shutter.h"
#include "ios_link.h"
#include "../libs/tficon/tficon.h"

#define BTN_X    233
#define BTN_Y    238
#define BTN_R    92
#define FLASH_MS 220

static const uint8_t TIMER_S[] = {0, 3, 10};
#define N_TIMER ((int)(sizeof TIMER_S / sizeof TIMER_S[0]))

enum {
    H_NONE,
    H_SHUTTER,
    H_TIMER
};

static int s_timer;      // the index in TIMER_S (store "cam_timer")
static int64_t s_fire;   // the countdown ends (0: none)
static int s_said;       // the last second of the countdown that beeped
static int64_t s_flash;  // the time of the last photo
static int s_shots;
static int s_down;
static bool s_failed;  // no memory for the Bluetooth service

static int hit(int x, int y)
{
    const int dx = x - X(BTN_X), dy = y - Y(BTN_Y), r = px(BTN_R + 10);
    if (dx * dx + dy * dy <= r * r) {
        return H_SHUTTER;
    }
    return ui_hit(x, y, X(143), Y(362), px(180), px(52), px(8)) ? H_TIMER : H_NONE;
}

static void shoot(int64_t now)
{
    s_fire = 0;
    if (ble_shutter_press()) {
        s_shots++;
        s_flash = now;
        sfx_ui(SFX_CLICK);
    } else {
        sfx_ui(SFX_BACK);
    }
}

// the button: a photo, the start of the countdown, or its end with no photo
static void press(int64_t now)
{
    if (s_fire) {
        s_fire = 0;
        sfx_ui(SFX_BACK);
    } else if (!ble_shutter_ready() || !TIMER_S[s_timer]) {
        shoot(now);
    } else {
        s_said = 0;
        s_fire = now + TIMER_S[s_timer] * 1000;
    }
}

static void enter(int64_t now)
{
    (void)now;
    s_fire = s_flash = 0;
    s_shots = 0;
    s_down = H_NONE;
    s_timer = (int)store_get("cam_timer", 0) % N_TIMER;
    app_key_presses();  // (the presses before the app opened)
    ios_status_t st;
    ios_link_status(&st);
    s_failed = st.state != IOS_OFF && !ble_shutter_start();
}

static void leave(void)
{
    s_fire = 0;
}

static void input(const input_event_t *ev)
{
    f466_layout();
    if (ev->kind == IN_DOWN) {
        s_down = hit(ev->x, ev->y);
    } else if (ev->kind == IN_UP) {
        s_down = H_NONE;
    } else if (ev->kind == IN_TAP) {
        const int h = hit(ev->x, ev->y);
        if (h == H_SHUTTER) {
            press(ev->t_ms);
        } else if (h == H_TIMER && !s_fire) {
            s_timer = (s_timer + 1) % N_TIMER;
            store_set("cam_timer", (uint32_t)s_timer);
            sfx_ui(SFX_CLICK);
        }
    }
}

static int left_s(int64_t now)
{
    return (int)((s_fire - now + 999) / 1000);
}

static void update(int64_t now)
{
    if (app_key_presses() > 0) {
        press(now);
    }
    if (!s_fire) {
        return;
    }
    if (now >= s_fire) {
        shoot(now);
    } else if (left_s(now) != s_said) {
        s_said = left_s(now);
        sfx_ui(SFX_BEEP);
    }
}

static bool counting(void)
{
    return s_fire != 0;
}

// the state (its colour in c), and what to do about it (hint)
static const char *state_line(uint16_t *c, const char **hint)
{
    ios_status_t st;
    ios_link_status(&st);
    *c = theme_role(THEME_R_WARN);
    if (st.state == IOS_OFF) {
        *hint = "SETUP > IPHONE: ON";
        return "THE IPHONE LINK IS OFF";
    }
    if (s_failed || st.state == IOS_FAILED) {
        *hint = "CLOSE IT AND TRY AGAIN";
        return "NO MEMORY FOR BLUETOOTH NOW";
    }
    if (ble_shutter_ready()) {
        *c = theme_role(THEME_R_OK);
        *hint = "OPEN THE CAMERA ON THE IPHONE";
        return "READY";
    }
    *c = theme_role(THEME_R_TEXT_2);
    *hint = st.paired ? "KEEP THE IPHONE NEAR" : "PAIR IT IN THE APP IPHONE";
    return st.state == IOS_READY || st.state == IOS_LINKING ? "CONNECTING..." : "WAITING FOR THE IPHONE";
}

static void render(int64_t now)
{
    f466_layout();
    tfd_screen();
    tfd_noclip();
    gfx_fill(theme_role(THEME_R_BG));
    const kfont_t *label = theme_kf(&KF_LABEL);
    uint16_t c;
    const char *hint, *line = state_line(&c, &hint);
    const bool ready = ble_shutter_ready();
    ui_text_c(theme_kf(&KF_NAME), X(233), Y(70), "CAMERA REMOTE",
              theme_role(theme_glass() ? THEME_R_TEXT : THEME_R_GOLD));
    tfd_text_c(label, X(233), Y(102), line, c, px(330));
    tfd_text_c(label, X(233), Y(126), hint, theme_role(THEME_R_TEXT_2), px(360));

    // the shutter: a ring and a disc, as on the phone
    const bool hot = s_down == H_SHUTTER || (s_flash && now - s_flash < FLASH_MS);
    const uint16_t white = theme_role(THEME_R_WHITE), dim = theme_role(THEME_R_CARD_HI);
    ui_ring(X(BTN_X), Y(BTN_Y), px(BTN_R), px(7), ready ? white : dim, 255);
    ui_circle(X(BTN_X), Y(BTN_Y), px(hot ? BTN_R - 22 : BTN_R - 14),
              s_fire  ? theme_role(THEME_R_GOLD)
              : ready ? white
                      : dim,
              255);
    char b[24];
    if (s_fire) {
        snprintf(b, sizeof b, "%d", left_s(now));
        ui_text_c(theme_kf(&KF_TITLE), X(BTN_X), Y(BTN_Y) + KF_TITLE.asc / 2, b, theme_role(THEME_R_ON_SOLID));
    }

    // the timer, and the count
    f466_box(X(143), Y(362), px(180), px(52), px(26), s_down == H_TIMER ? THEME_GLASS_PRESS : THEME_GLASS_KEY);
    if (TIMER_S[s_timer]) {
        snprintf(b, sizeof b, "TIMER: %d S", TIMER_S[s_timer]);
    } else {
        snprintf(b, sizeof b, "TIMER: OFF");
    }
    ui_text_c(theme_kf(&KF_TEXT), X(233), Y(388) + KF_TEXT.asc / 2, b, theme_role(THEME_R_TEXT));
    if (s_shots) {
        snprintf(b, sizeof b, "%d SENT", s_shots);
        tfd_text_c(label, X(233), Y(438), b, theme_role(THEME_R_TEXT_2), px(150));
    }
}

// the icon: a camera; its flash fires
static void icon(int x, int y, int s)
{
    tfi_begin(x, y, s);
    tfi_tile(x, y, s, tfi_hex(0xffb24a), tfi_hex(0xc2410c));
    const float u = s / 100.0f, ph = tfi_ph(2);
    const int bx = x + (int)(16 * u), by = y + (int)(32 * u), bw = (int)(68 * u), bh = (int)(46 * u);
    tfi_rbox(x + (int)(36 * u), y + (int)(23 * u), (int)(28 * u), (int)(14 * u), (int)(5 * u), tfi_hex(0xe6e9f5),
             tfi_hex(0xaab4d8), 256);
    tfi_drop(bx, by, bw, bh, (int)(10 * u), (int)(3 * u), 80);
    tfi_gloss_box(bx, by, bw, bh, (int)(10 * u), tfi_hex(0xf6f7ff), tfi_hex(0xb4bcdc));
    const float cx = x + 50 * u, cy = y + 55 * u;
    tfd_disc(cx, cy, 17 * u, tfi_hex(0x15182c), 256);
    tfd_disc(cx, cy, 12 * u, tfi_hex(0x2f6fe0), 256);
    tfd_disc(cx - 4 * u, cy - 4 * u, 4 * u, tfi_hex(0xbfe0ff), 256);
    const float f = tfi_step(0.0f, 0.06f, ph) * (1 - tfi_step(0.06f, 0.3f, ph));
    tfd_disc(x + 74 * u, y + 41 * u, 3 * u, tfi_hex(0xffd96a), 256);
    if (f > 0) {
        tfi_spark(x + 74 * u, y + 41 * u, 15 * u, (int)(256 * f));
    }
    tfi_end();
}

const app_t app_camera = {
        .name = "CAMERA REMOTE",
        .landscape = true,
        .enter = enter,
        .leave = leave,
        .input = input,
        .update = update,
        .render = render,
        .draw_icon = icon,
        .awake = ble_shutter_ready,  // (all eyes are on the phone: the screen of the board stays on)
        .background = counting,      // (the countdown ends also with the screen off)
        .round = BOARD_ROUND ? APP_ROUND_HI : 0,
        .round_fit = !BOARD_ROUND,
        .key = APP_KEY_BOOT,  // the BOOT key is the shutter
        .run = true,
};
