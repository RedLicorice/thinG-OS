// IPHONE: the screen of the iPhone link (ios_link.h). The state of the link (off, waiting for the iPhone, connected
// to <name>), the one line of the pairing, and the music of the phone (AMS) with big keys: previous, play / pause,
// next, volume - and +. The notices of the phone go to the notices of the board under the name IPHONE.
// The layout is for the round panel of 466 x 466 (APP_ROUND_HI); on another frame it scales into the middle square.
// The colours are the roles of the theme (CLASSIC and AMOLED NERO, tfn/theme.h).
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "app.h"
#include "board.h"
#include "gfx.h"
#include "kfont.h"
#include "uikit.h"
#include "tfn/theme.h"
#include "ios_link.h"
#include "../libs/tficon/tficon.h"

// the keys (the hit boxes of the last frame)
enum {
    K_NONE = -1,
    K_PREV,
    K_PLAY,
    K_NEXT,
    K_VDOWN,
    K_VUP,
    K_N
};
static const int KEY_CMD[K_N] = {AMS_CMD_PREV, AMS_CMD_TOGGLE, AMS_CMD_NEXT, AMS_CMD_VOL_DOWN, AMS_CMD_VOL_UP};

static float s_k;            // the scale: the frame of 466 px into the frame of this panel
static int s_x0, s_y0;       // the top left of the 466 square
static int s_down = K_NONE;  // the key under the finger
static int64_t s_flash_until;
static int s_flash = K_NONE;  // the key that was pressed (a short flash)

static int px(float v)
{
    return (int)lroundf(v * s_k);
}
static int X(float v)
{
    return s_x0 + px(v);
}
static int Y(float v)
{
    return s_y0 + px(v);
}

static void layout(void)
{
    const int side = gfx_w < gfx_h ? gfx_w : gfx_h;
    s_k = side / 466.0f;
    s_x0 = (gfx_w - side) / 2;
    s_y0 = (gfx_h - side) / 2;
}

// the box of a key in the 466 frame: the transport keys are discs, the volume keys pills
static void key_box(int k, float *cx, float *cy, float *w, float *h)
{
    static const float B[K_N][4] = {
            {118, 330, 84, 84}, {233, 330, 104, 104}, {348, 330, 84, 84}, {172, 404, 112, 48}, {294, 404, 112, 48},
    };
    *cx = B[k][0];
    *cy = B[k][1];
    *w = B[k][2];
    *h = B[k][3];
}

static int key_at(int x, int y)
{
    for (int k = 0; k < K_N; k++) {
        float cx, cy, w, h;
        key_box(k, &cx, &cy, &w, &h);
        const int m = px(10);  // (a margin for a thumb)
        if (ui_hit(x, y, X(cx - w / 2), Y(cy - h / 2), px(w), px(h), m)) {
            return k;
        }
    }
    return K_NONE;
}

// a box in the look of the theme: glass on black, or the classic card
static void box(int x, int y, int w, int h, int r, int kind)
{
    if (theme_glass()) {
        theme_glass_box(x, y, w, h, r, kind);
        return;
    }
    const uint16_t fill = kind == THEME_GLASS_GOLD    ? theme_role(THEME_R_GOLD)
                          : kind == THEME_GLASS_PRESS ? theme_role(THEME_R_PRESS)
                          : kind == THEME_GLASS_KEY   ? theme_role(THEME_R_CARD_HI)
                                                      : theme_role(THEME_R_CARD);
    ui_rbox(x, y, w, h, r, fill, theme_role(THEME_R_STROKE), kind == THEME_GLASS_CARD ? 1 : 0);
}

// the symbol of a key (the 466 frame, centre cx, cy)
static void key_symbol(int k, float cx, float cy, bool playing, uint16_t c)
{
    const float u = s_k;
    const float x = s_x0 + cx * u, y = s_y0 + cy * u;
    if (k == K_PLAY && playing) {  // pause: two bars
        tfd_rect((int)(x - 15 * u), (int)(y - 17 * u), (int)(10 * u), (int)(34 * u), c, 256);
        tfd_rect((int)(x + 5 * u), (int)(y - 17 * u), (int)(10 * u), (int)(34 * u), c, 256);
    } else if (k == K_PLAY) {
        const float p[6] = {x - 11 * u, y - 19 * u, x - 11 * u, y + 19 * u, x + 20 * u, y};
        tfd_poly(p, 3, c, 256);
    } else if (k == K_PREV || k == K_NEXT) {
        const float d = k == K_NEXT ? 1.0f : -1.0f;  // (next: the triangles point right)
        for (int i = 0; i < 2; i++) {
            const float o = (i ? 2 : -14) * u * d;
            const float p[6] = {x + o - 8 * u * d, y - 12 * u, x + o - 8 * u * d, y + 12 * u, x + o + 10 * u * d, y};
            tfd_poly(p, 3, c, 256);
        }
        tfd_rect((int)(x + d * 14 * u - 2 * u), (int)(y - 12 * u), (int)(4 * u) + 1, (int)(24 * u), c, 256);
    } else {
        ui_text_c(theme_kf(&KF_TEXT), (int)x, (int)(y + KF_TEXT.asc / 2), k == K_VUP ? "VOL +" : "VOL -", c);
    }
}

static void draw_keys(const ams_now_t *m, bool on, int64_t now)
{
    for (int k = 0; k < K_N; k++) {
        float cx, cy, w, h;
        key_box(k, &cx, &cy, &w, &h);
        const bool hot = s_down == k || (s_flash == k && now < s_flash_until);
        const int kind = hot ? THEME_GLASS_PRESS : k == K_PLAY && on ? THEME_GLASS_GOLD : THEME_GLASS_KEY;
        box(X(cx - w / 2), Y(cy - h / 2), px(w), px(h), px(h / 2), kind);
        uint16_t c = on ? theme_role(THEME_R_TEXT) : theme_role(THEME_R_TEXT_2);
        if (k == K_PLAY && on && !hot) {
            c = theme_glass() ? theme_role(THEME_R_WHITE) : theme_role(THEME_R_ON_SOLID);
        }
        key_symbol(k, cx, cy, m->state == AMS_PLAYING, c);
    }
}

// the line of the state and its colour
static const char *state_line(const ios_status_t *st, char *b, int n, uint16_t *c)
{
    *c = theme_role(THEME_R_TEXT_2);
    switch (st->state) {
    case IOS_OFF:
        return "OFF: SETUP > IPHONE";
    case IOS_FAILED:
        *c = theme_role(THEME_R_WARN);
        return "NO MEMORY FOR BLUETOOTH NOW";
    case IOS_PAUSED:
        *c = theme_role(THEME_R_WARN);
        return "PAUSED: AN APP HAS BLUETOOTH";
    case IOS_LINKING:
        return "CONNECTING...";
    case IOS_READY:
        *c = theme_role(THEME_R_OK);
        snprintf(b, (size_t)n, "CONNECTED TO %s", st->peer[0] ? st->peer : "THE IPHONE");
        return b;
    default:
        return st->paired ? "WAITING FOR THE IPHONE" : "WAITING FOR AN IPHONE";
    }
}

// the card: the music that plays, or the pairing, or what the link does
static void draw_card(const ios_status_t *st, const ams_now_t *m, bool music)
{
    const kfont_t *name = theme_kf(&KF_NAME), *text = theme_kf(&KF_TEXT), *label = theme_kf(&KF_LABEL);
    const int x = X(60), y = Y(134), w = px(346), h = px(146);
    const int cx = X(233), tw = px(300);
    box(x, y, w, h, px(28), THEME_GLASS_CARD);
    const uint16_t t1 = theme_role(THEME_R_TEXT), t2 = theme_role(THEME_R_TEXT_2), acc = theme_role(THEME_R_GOLD);
    if (music && (m->title[0] || m->artist[0])) {
        tfd_text_c(label, cx, Y(166), m->player[0] ? m->player : "NOW PLAYING", acc, tw);
        tfd_text_c(name, cx, Y(208), m->title[0] ? m->title : "-", t1, tw);
        tfd_text_c(text, cx, Y(240), m->artist, t2, tw);
        char b[40];
        snprintf(b, sizeof b, "%s%s", m->state == AMS_PLAYING ? "PLAYING" : "PAUSED", m->volume >= 0 ? "   VOL " : "");
        if (m->volume >= 0) {
            snprintf(b + strlen(b), sizeof b - strlen(b), "%d%%", m->volume);
        }
        tfd_text_c(label, cx, Y(266), b, t2, tw);
        return;
    }
    if (st->state == IOS_WAITING || st->state == IOS_OFF) {
        // the pairing: one line, in two parts for the round panel
        char b[64];
        tfd_text_c(label, cx, Y(170),
                   st->pairing ? "PAIRING: OPEN. ON THE IPHONE:" : "TO PAIR, ON THE IPHONE:", st->pairing ? acc : t2,
                   tw);
        tfd_text_c(text, cx, Y(208), "SETTINGS > BLUETOOTH >", t1, tw);
        snprintf(b, sizeof b, "%s", st->name);
        tfd_text_c(theme_kf(&KF_BIG), cx, Y(252), b, acc, tw);
        return;
    }
    tfd_text_c(label, cx, Y(176), music ? "NOTHING PLAYS" : "NO MUSIC SERVICE", acc, tw);
    char b[48];
    snprintf(b, sizeof b, "NOTICES: %s", st->ancs ? "ON" : st->state == IOS_READY ? "MISSING" : "...");
    tfd_text_c(text, cx, Y(214), b, t1, tw);
    snprintf(b, sizeof b, "%lu SINCE THE START", (unsigned long)st->notices);
    tfd_text_c(label, cx, Y(246), b, t2, tw);
}

static void enter(int64_t now)
{
    (void)now;
    s_down = s_flash = K_NONE;
}

static void input(const input_event_t *ev)
{
    layout();
    if (ev->kind == IN_DOWN) {
        s_down = key_at(ev->x, ev->y);
    } else if (ev->kind == IN_UP) {
        s_down = K_NONE;
    } else if (ev->kind == IN_TAP) {
        const int k = key_at(ev->x, ev->y);
        if (k != K_NONE) {
            ios_link_media_cmd(KEY_CMD[k]);
            s_flash = k;
            s_flash_until = ev->t_ms + 180;
        }
    }
}

static void update(int64_t now)
{
    (void)now;
}

static void render(int64_t now)
{
    layout();
    tfd_screen();
    tfd_noclip();
    gfx_fill(theme_role(THEME_R_BG));
    ios_status_t st;
    ams_now_t m;
    ios_link_status(&st);
    const bool music = ios_link_media(&m);
    ui_text_c(theme_kf(&KF_BIG), X(233), Y(80), "IPHONE",
              theme_glass() ? theme_role(THEME_R_TEXT) : theme_role(THEME_R_GOLD));
    char b[64];
    uint16_t c;
    const char *line = state_line(&st, b, sizeof b, &c);
    tfd_text_c(theme_kf(&KF_LABEL), X(233), Y(114), line, c, px(330));
    draw_card(&st, &m, music);
    draw_keys(&m, music, now);
}

// the icon: a phone with a note and a bell on its screen
static void icon(int x, int y, int s)
{
    tfi_begin(x, y, s);
    tfi_tile(x, y, s, tfi_hex(0x5a8dff), tfi_hex(0x1c2f8a));
    const float u = s / 100.0f, ph = tfi_ph(2);
    const int bx = x + (int)(31 * u), by = y + (int)(14 * u), bw = (int)(38 * u), bh = (int)(72 * u);
    tfi_drop(bx, by, bw, bh, (int)(9 * u), (int)(3 * u), 80);
    tfi_gloss_box(bx, by, bw, bh, (int)(9 * u), tfi_hex(0xf2f4ff), tfi_hex(0xaab4d8));
    tfi_rbox(bx + (int)(4 * u), by + (int)(7 * u), bw - (int)(8 * u), bh - (int)(14 * u), (int)(5 * u),
             tfi_hex(0x15182c), tfi_hex(0x2a2f55), 256);
    tfd_rrect(x + (int)(44 * u), by + (int)(2 * u), (int)(12 * u), (int)(3 * u), (int)(1.5f * u), tfi_hex(0x15182c),
              256);
    // a notice that drops in, and a note that beats
    const float k = tfi_step(0.05f, 0.35f, ph);
    tfi_rbox(bx + (int)(7 * u), by + (int)((12 + 4 * (1 - k)) * u), bw - (int)(14 * u), (int)(11 * u), (int)(4 * u),
             tfi_hex(0xffd96a), tfi_hex(0xf2a516), (int)(256 * k));
    const float beat = 1 + 0.12f * fsin(ph * 6.2831f);
    const float nx = x + 50 * u, ny = by + 48 * u;
    tfd_disc(nx - 4 * u, ny + 8 * u, 5 * u * beat, tfi_hex(0x8fd1ff), 256);
    tfd_rect((int)(nx), (int)(ny - 12 * u), (int)(2.4f * u) + 1, (int)(20 * u), tfi_hex(0x8fd1ff), 256);
    tfd_rect((int)(nx), (int)(ny - 12 * u), (int)(8 * u), (int)(3 * u) + 1, tfi_hex(0x8fd1ff), 256);
    tfi_end();
}

const app_t app_iphone = {
        .name = "IPHONE",
        .landscape = true,
        .enter = enter,
        .input = input,
        .update = update,
        .render = render,
        .draw_icon = icon,
        .round = BOARD_ROUND ? APP_ROUND_HI : 0,
        .round_fit = !BOARD_ROUND,
        .run = true,
};
