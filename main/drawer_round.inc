// THE DRAWER OF THE WATCH (CONFIG_TFN_WATCHFACE): the settings panel as a round sheet that fills the panel. Included in
// sysui_panel.c only: the pull, the values of the sliders and the items of the app are the ones of the panel.
// THE PAGES, side by side:
// - CONTROLS (it opens here): BRIGHTNESS on the left rim and VOLUME on the right rim (a finger along the rim, or a tap),
//   the switches WIFI, IPHONE (its Bluetooth link), NOTIFY (the sound of the notices) and SOUND, SETTINGS and MENU;
// - NOTIFICATIONS at its left (a swipe to the right): the round list of the notices (notify_round.h);
// - NOW PLAYING at its right (a swipe to the left), and above it the list of its sources (drawer_media.inc);
// - the items of the app at the right of that, only for an app that has some: a game has its RESTART or its ZOOM nowhere
//   else.
// A swipe up closes it (in the notices: from the bottom, where the list does not scroll), and so does BACK.
// THE FRAME: the sheet is always drawn in the 466 frame. An app with another frame gets it back at the close; it is not
// drawn while the drawer shows (an app with app_t.run goes on, its picture stands still).
#include "clock_text.h"
#include "tfn/frame466.h"
#include "ios_link.h"
#include "media_symbol.h"
#include "notify_round.h"
#include "tfn/page_slide.h"
#include "rndlay/rndlay.h"
#include "standby.h"
#include "tfn_util.h"
#include "wifi.h"

#define DW_ARC_R   207  // the sliders: the middle of the band, its half width, its half angle
#define DW_ARC_TH  11
#define DW_ARC_DEG 44.0f
#define DW_MOVE    12  // px: a touch is no tap any more
#define DW_SIDE    18  // px: a side swipe takes the pages
#define DW_UP      30  // px: a swipe up closes the drawer

enum {
    DP_NOTES = -1,
    DP_CTL,
    DP_MEDIA,
    DP_APP,
    DP_SRC  // (above DP_MEDIA: the sources of the music)
};
enum {
    DH_NONE,
    DH_BRI,
    DH_VOL,
    DH_WIFI,
    DH_IOS,
    DH_PING,
    DH_MUTE,
    DH_SETUP,
    DH_MENU,
    DH_PREV,
    DH_PLAY,
    DH_NEXT,
    DH_VDOWN,
    DH_VUP,
    DH_SRC,
    DH_SRC0,       // + the source
    DH_CHIP = 100  // + the chip
};
static struct {
    bool on;
    int frame;         // the frame of the app: 0, 1 or 2 (gfx_set_native)
    const app_t *app;  // the app under the drawer
    int page;
    uint16_t *sheet;  // the picture of the page while the drawer moves up or down
    // the slide to the page other
    uint16_t *left, *right;
    int other;
    float off, to, base, lim, vel;
    int64_t at;
    bool slide, drag, vert;
    // the touch
    bool down, moved;
    int hit, x0, y0, l0;  // (l0: the last place of the finger, along the slide)
    int64_t lt;
} s_dw;

static uint16_t *dw_pic(void)
{
    return heap_caps_malloc((size_t)gfx_w * gfx_h * 2, MALLOC_CAP_SPIRAM);
}
static void dw_pics_free(void)
{
    heap_caps_free(s_dw.left);
    heap_caps_free(s_dw.right);
    s_dw.left = s_dw.right = NULL;
    s_dw.slide = s_dw.drag = false;
}
static bool dw_menu_key(void)  // MENU: not over the menu itself
{
    return !s_pmenu || standby_on();
}

// a band of the circle (cx, cy, r) from the angle a0 to a1 (degrees, 0 = right, + = up), th = its half width
static void dw_band(float cx, float cy, float r, float a0, float a1, float th, uint16_t c)
{
    const int n = (int)(fabsf(a1 - a0) * 0.01745f * r / (th * 0.35f + 0.6f)) + 1;
    for (int i = 0; i <= n; i++) {
        const float a = (a0 + (a1 - a0) * i / n) * 0.01745329f;
        tfd_disc(cx + r * cosf(a), cy - r * sinf(a), th, c, 256);
    }
}
#include "drawer_media.inc"

// ---------------------------------------------------------------- the places (the 466 frame)
static void dw_disc(int h, int *x, int *y, int *r)
{
#if CONFIG_TFN_IOS_LINK
    static const int16_t P[][2] = {{178, 148}, {288, 148}, {178, 254}, {288, 254}};
#else
    static const int16_t P[][2] = {{150, 200}, {-200, 0}, {233, 200}, {316, 200}};  // (no iPhone link)
#endif
    *x = X(P[h - DH_WIFI][0]);
    *y = Y(P[h - DH_WIFI][1]);
    *r = px(36);
}
static void dw_pill(int h, int *x, int *y, int *w, int *hh)
{
    const bool two = dw_menu_key();
    *w = px(two ? 118 : 160);
    *hh = px(46);
    *x = X(two ? (h == DH_SETUP ? 109 : 239) : 153);
    *y = Y(330);
}
// the angle of a point over the horizontal, in degrees (0 = 3 o'clock and 9 o'clock, + = up)
static float dw_angle(int x, int y)
{
    return atan2f((float)(Y(233) - y), (float)abs(x - X(233))) * 57.29578f;
}
static int dw_hit(int x, int y)
{
    if (s_dw.page == DP_MEDIA || s_dw.page == DP_SRC) {
        md_read();
        return md_hit(s_dw.page, x, y);
    }
    if (s_dw.page == DP_APP) {
        for (int k = 0; k < s_ni; k++) {
            if (in_pbox(&s_cb[k], x, y, 0)) {
                return DH_CHIP + k;
            }
        }
        return DH_NONE;
    }
    const int dx = x - X(233), dy = y - Y(233), in = px(DW_ARC_R - 30);
    if (dx * dx + dy * dy >= in * in && fabsf(dw_angle(x, y)) <= DW_ARC_DEG + 6) {
        return dx < 0 ? DH_BRI : DH_VOL;
    }
    for (int h = DH_WIFI; h <= DH_MUTE; h++) {
        int cx, cy, r;
        dw_disc(h, &cx, &cy, &r);
        if (rl_hit(x, y, cx, cy, r + px(6))) {
            return h;
        }
    }
    for (int h = DH_SETUP; h <= (dw_menu_key() ? DH_MENU : DH_SETUP); h++) {
        int bx, by, w, hh;
        dw_pill(h, &bx, &by, &w, &hh);
        if (ui_hit(x, y, bx, by, w, hh, px(5))) {
            return h;
        }
    }
    return DH_NONE;
}

// ---------------------------------------------------------------- the drawing
static void dw_slider(int c)
{
    const bool vol = c == PC_VOL, muted = vol && g_settings.mute, boosted = vol && !muted && g_settings.volume > 100;
    const float v = slider_get(c), k = s_k, cx = X(233), cy = Y(233), r = DW_ARC_R * k;
    // (the left band runs from the lower left to the upper left: the angles go down)
    const float a0 = vol ? -DW_ARC_DEG : 180 + DW_ARC_DEG, a1 = vol ? DW_ARC_DEG : 180 - DW_ARC_DEG;
    const float a = a0 + (a1 - a0) * v;
    const uint16_t accent = muted     ? THEME_PANEL_TEXT_DIM
                            : boosted ? THEME_PANEL_BOOST
                            : vol     ? THEME_PANEL_VOL
                                      : THEME_PANEL_BRI;
    dw_band(cx, cy, r, a0, a1, DW_ARC_TH * k, THEME_PANEL_TRACK);
    dw_band(cx, cy, r, a0, a, DW_ARC_TH * k, accent);
    const float ra = a * 0.01745329f, kx = cx + r * cosf(ra), ky = cy - r * sinf(ra);
    if (s_grab == c) {
        tfd_disc(kx, ky, 21 * k, accent, 110);
    }
    tfd_disc(kx, ky, 14 * k, THEME_PANEL_KNOB, 256);
    // the sign at the lower end: a sun, a speaker
    const float ea = (vol ? -DW_ARC_DEG - 10 : 180 + DW_ARC_DEG + 10) * 0.01745329f;
    const float ex = cx + r * cosf(ea), ey = cy - r * sinf(ea);
    const uint16_t t = THEME_PANEL_TEXT;
    if (vol) {
        tfd_rect((int)(ex - 9 * k), (int)(ey - 3 * k), (int)(6 * k), (int)(7 * k), t, 256);
        const float p[8] = {ex - 5 * k, ey - 3 * k, ex + 1 * k, ey - 8 * k,
                            ex + 1 * k, ey + 9 * k, ex - 5 * k, ey + 4 * k};
        tfd_poly(p, 4, t, 256);
        dw_band(ex + 1 * k, ey, 7 * k, -40, 40, 1.2f * k, t);
    } else {
        tfd_disc(ex, ey, 5 * k, t, 256);
        for (int i = 0; i < 8; i++) {
            const float q = i * 0.7853982f;
            tfd_disc(ex + 9.5f * k * cosf(q), ey + 9.5f * k * sinf(q), 1.6f * k, t, 256);
        }
    }
}
static void dw_symbol(int h, float x, float y, bool on, uint16_t c)
{
    const float k = s_k;
    if (h == DH_WIFI) {
        tfd_disc(x, y + 11 * k, 3 * k, c, 256);
        for (int i = 1; i <= 3; i++) {
            dw_band(x, y + 11 * k, (3 + 7 * i) * k, 45, 135, 1.7f * k, c);
        }
    } else if (h == DH_IOS) {  // a phone
        tfd_rrect((int)(x - 9 * k), (int)(y - 16 * k), (int)(18 * k), (int)(32 * k), (int)(4 * k), c, 256);
        tfd_rect((int)(x - 6 * k), (int)(y - 11 * k), (int)(12 * k), (int)(20 * k), theme_role(THEME_R_BG), 200);
    } else if (h == DH_PING) {  // a bell
        tfd_disc(x, y - 4 * k, 9 * k, c, 256);
        tfd_rect((int)(x - 9 * k), (int)(y - 4 * k), (int)(18 * k) + 1, (int)(10 * k), c, 256);
        tfd_rrect((int)(x - 13 * k), (int)(y + 5 * k), (int)(26 * k), (int)(4 * k), (int)(2 * k), c, 256);
        tfd_disc(x, y + 12 * k, 3 * k, c, 256);
    } else {  // a speaker
        tfd_rect((int)(x - 14 * k), (int)(y - 5 * k), (int)(8 * k), (int)(11 * k), c, 256);
        const float p[8] = {x - 8 * k, y - 5 * k, x + 1 * k, y - 13 * k, x + 1 * k, y + 14 * k, x - 8 * k, y + 6 * k};
        tfd_poly(p, 4, c, 256);
        dw_band(x + 1 * k, y, 8 * k, -45, 45, 1.6f * k, c);
        dw_band(x + 1 * k, y, 14 * k, -45, 45, 1.6f * k, c);
    }
    if (!on) {  // off: a line over it
        for (int i = -16; i <= 16; i++) {
            tfd_disc(x + i * k, y + i * k, 1.8f * k, c, 256);
        }
    }
}
static bool dw_state(int h)
{
    return h == DH_WIFI   ? !wifi_user_off() && wifi_saved()
           : h == DH_IOS  ? ios_link_enabled()
           : h == DH_PING ? notify_ping()
                          : !g_settings.mute;
}
static void dw_switch(int h)
{
    static const char *const NAME[] = {"WIFI", "IPHONE", "NOTIFY", "SOUND"};
    int x, y, r;
    dw_disc(h, &x, &y, &r);
    const bool on = dw_state(h), down = s_dw.hit == h;
    f466_box(x - r, y - r, 2 * r, 2 * r, r, down ? THEME_GLASS_PRESS : on ? THEME_GLASS_GOLD : THEME_GLASS_KEY);
    const uint16_t c = theme_role(!on ? THEME_R_TEXT_2 : theme_glass() ? THEME_R_WHITE : THEME_R_ON_SOLID);
    dw_symbol(h, (float)x, (float)y, on, c);
    ui_text_c(&KF_LABEL, x, y + r + px(17), NAME[h - DH_WIFI], theme_role(on ? THEME_R_TEXT : THEME_R_TEXT_2));
}
static void dw_controls(void)
{
    char b[24];
    // the top line: the time, or the value of the slider under the finger
    if (s_grab >= 0) {
        const bool vol = s_grab == PC_VOL;
        snprintf(b, sizeof b, "%s %d%%", vol ? "VOLUME" : "BRIGHTNESS",
                 vol ? (int)g_settings.volume : (int)lroundf(slider_get(s_grab) * 100));
        ui_text_c(&KF_TEXT, X(233), Y(72), b, THEME_PANEL_TEXT);
    } else if (clock_time_ok()) {
        clock_text(b, sizeof b);
        ui_text_c(&KF_BIG, X(233), Y(76), b, THEME_PANEL_TEXT);
    }
    dw_slider(PC_BRI);
    dw_slider(PC_VOL);
    for (int h = DH_WIFI; h <= DH_MUTE; h++) {
        dw_switch(h);
    }
    for (int h = DH_SETUP; h <= (dw_menu_key() ? DH_MENU : DH_SETUP); h++) {
        int x, y, w, hh;
        dw_pill(h, &x, &y, &w, &hh);
        f466_box(x, y, w, hh, hh / 2, s_dw.hit == h ? THEME_GLASS_PRESS : THEME_GLASS_KEY);
        ui_text_c(&KF_NAME, x + w / 2, y + (hh + KF_NAME.asc) / 2 - 1, h == DH_SETUP ? "SETTINGS" : "MENU",
                  THEME_PANEL_TEXT);
    }
}
static void dw_items(void)
{
    const pdef_t *d = lay();
    const char *name = s_dw.app && s_dw.app->name ? s_dw.app->name : "";
    ui_text_c(&KF_TEXT, X(233), Y(80), name, THEME_PANEL_APP_NAME);
    for (int c = PC_N; c < PC_N + s_ni; c++) {
        draw_chip(d, c, 0);
    }
}
static void dw_page(int page, int64_t now)
{
    gfx_clip_reset();
    if (page == DP_NOTES) {
        nround_draw(now);
    } else {
        gfx_fill(theme_role(THEME_R_BG));
        tfd_screen();
        tfd_noclip();
        if (page == DP_CTL) {
            dw_controls();
        } else if (page == DP_MEDIA || page == DP_SRC) {
            md_read();
            if (page == DP_SRC) {
                md_sources();
            } else {
                md_page(now);
            }
        } else {
            dw_items();
        }
        // the places of the pages, and the handle: it goes up
        const int n = s_ni ? 4 : 3;
        for (int i = 0; i < n && page != DP_SRC; i++) {
            const bool here = i - 1 == page;
            ui_circle(X(233) + px((i * 2 - n + 1) * 9), Y(408), px(here ? 5 : 3),
                      theme_role(here ? THEME_R_GOLD : THEME_R_TEXT_2), 255);
        }
        ui_rrect(X(211), Y(438), px(44), px(5), px(2), THEME_PANEL_TEXT_DIM);
    }
}
static void dw_into(uint16_t *buf, int page, int64_t now)
{
    uint16_t *const keep = g_fb;
    g_fb = buf;
    dw_page(page, now);
    g_fb = keep;
    tfd_screen();
}

// ---------------------------------------------------------------- the pages
static void dw_arrive(int page)
{
    dw_pics_free();
    s_dw.page = page;
    s_dw.hit = DH_NONE;
    ios_link_fast(page == DP_MEDIA);
    if (page == DP_NOTES) {
        notify_read_all();
    }
}
// the page to comes: from the side, or (vert) from above or below. dir 1 = the finger goes to the right, or down
static void dw_slide_to(int to, bool vert, int dir)
{
    const int64_t now = tfn_now_ms();
    s_dw.hit = DH_NONE;
    if (to == DP_NOTES) {
        nround_open(0);
    }
    s_dw.left = dw_pic();
    s_dw.right = dw_pic();
    if (!s_dw.left || !s_dw.right) {
        dw_arrive(to);  // (no memory for the pictures: the page at once)
        return;
    }
    dw_into(dir > 0 ? s_dw.right : s_dw.left, s_dw.page, now);
    dw_into(dir > 0 ? s_dw.left : s_dw.right, to, now);
    s_dw.other = to;
    s_dw.vert = vert;
    s_dw.lim = (float)(dir * (vert ? gfx_h : gfx_w));
    s_dw.off = s_dw.to = s_dw.base = 0;
    s_dw.at = now;
    s_dw.slide = s_dw.drag = true;
}
// the page at the side; false = there is none
static bool dw_slide(int dir)
{
    const int to = s_dw.page - dir;
    if (s_dw.page == DP_SRC || to < DP_NOTES || to > DP_APP || (to == DP_APP && !s_ni)) {
        return false;
    }
    dw_slide_to(to, false, dir);
    return true;
}
// the same with no finger: the page goes all the way
static void dw_go(int to, bool vert, int dir)
{
    dw_slide_to(to, vert, dir);
    if (s_dw.slide) {
        s_dw.drag = false;
        s_dw.to = s_dw.lim;
    }
}
// notify_round.c: a swipe to the left in the list
static void dw_notes_left(const input_event_t *ev)
{
    s_dw.x0 = s_dw.l0 = ev->x;
    dw_slide(-1);
}

// the drawer comes (after the copy of the app under it) and goes
static void dw_begin(void)
{
    dw_pics_free();
    s_dw.frame = !gfx_native() ? 0 : gfx_round_hi() ? 2 : 1;
    s_dw.app = app_current();
    s_dw.page = DP_CTL;
    s_dw.hit = DH_NONE;
    s_dw.down = false;
    s_dw.on = true;
    if (s_dw.frame != 2) {
        const int h = gfx_h;
        gfx_set_native(2);
        s_drag_y0 = s_drag_y0 * gfx_h / h;
    }
    f466_layout();
    nround_host(dw_notes_left);
}
static void dw_end(void)
{
    if (!s_dw.on) {
        return;
    }
    s_dw.on = false;
    ios_link_fast(false);
    dw_pics_free();
    heap_caps_free(s_dw.sheet);
    s_dw.sheet = NULL;
    nround_host(NULL);
    if (s_dw.app == app_current()) {
        gfx_set_native(s_dw.frame);  // (another app has its own frame already: switch_app)
    }
}

// ---------------------------------------------------------------- the touch
static void dw_act(int h)
{
    if (h >= DH_CHIP) {
        chip_act(PC_N + h - DH_CHIP, s_ptick - s_press_t, false);
        return;
    }
    switch (h) {
    case DH_WIFI:
        if (!wifi_saved()) {
            app_open(&app_settings);  // (no network yet: CONNECT > WIFI)
        } else if (wifi_user_off()) {
            wifi_reconnect();
        } else {
            wifi_disconnect();
        }
        break;
    case DH_PING:
        notify_set_ping(!notify_ping());
        break;
    case DH_MUTE:
        g_settings.mute = !g_settings.mute;
        audio_set_mute(g_settings.mute);
        s_pchanged = true;
        break;
    case DH_IOS:
        ios_link_set_enabled(!ios_link_enabled());
        break;
    case DH_SRC:
        dw_go(DP_SRC, true, 1);
        break;
    case DH_SETUP:
        app_open(&app_settings);
        break;
    case DH_MENU:
        if (s_pmenu) {
            standby_hide();
            panel_close();
        } else {
            standby_menu_next();
            app_open(&app_menu);
        }
        break;
    default:
        if (h < DH_PREV) {
            return;
        }
        if (md_act(h)) {
            dw_go(DP_MEDIA, true, -1);
        }
        break;
    }
    sfx_ui(SFX_CLICK);
}
static void dw_arc_at(int h, int x, int y)
{
    slider_set(h == DH_VOL ? PC_VOL : PC_BRI, (dw_angle(x, y) + DW_ARC_DEG) / (2 * DW_ARC_DEG));
}
static void dw_down(const input_event_t *ev)
{
    s_dw.down = true;
    s_dw.moved = false;
    s_dw.x0 = s_dw.l0 = ev->x;
    s_dw.y0 = ev->y;
    s_dw.vert = false;
    s_dw.lt = ev->t_ms;
    s_dw.vel = 0;
    s_dw.hit = s_dw.page == DP_NOTES ? DH_NONE : dw_hit(ev->x, ev->y);
    if (s_dw.hit >= DH_CHIP) {
        s_press = PC_N + s_dw.hit - DH_CHIP;  // (the look of the chip, the fill of its hold)
        s_press_t = s_ptick;
    }
    if (s_arm >= 0 && !(s_press >= PC_N && s_ci[s_press - PC_N] == s_arm)) {
        s_arm = -1;  // (a touch elsewhere: not armed)
    }
}
static void dw_move(const input_event_t *ev)
{
    const int dx = ev->x - s_dw.x0, dy = ev->y - s_dw.y0;
    const int64_t dt = ev->t_ms - s_dw.lt;
    if (dt > 0) {
        const int l = s_dw.vert ? ev->y : ev->x;
        s_dw.vel = s_dw.vel * 0.4f + (float)(l - s_dw.l0) / (float)dt * 0.6f;
        s_dw.l0 = l;
        s_dw.lt = ev->t_ms;
    }
    if (s_dw.drag) {
        const float o = s_dw.base + (s_dw.vert ? dy : dx), lo = s_dw.lim < 0 ? s_dw.lim : 0,
                    hi = s_dw.lim > 0 ? s_dw.lim : 0;
        s_dw.off = o < lo ? lo : o > hi ? hi : o;
        return;
    }
    if (s_grab >= 0) {
        dw_arc_at(s_dw.hit, ev->x, ev->y);
        return;
    }
    const bool notes = s_dw.page == DP_NOTES;
    if (!s_dw.moved && (abs(dx) >= px(DW_MOVE) || abs(dy) >= px(DW_MOVE))) {
        s_dw.moved = true;
        s_press = -1;
        if ((s_dw.hit == DH_BRI || s_dw.hit == DH_VOL) && abs(dy) >= abs(dx)) {
            s_grab = s_dw.hit == DH_VOL ? PC_VOL : PC_BRI;
            dw_arc_at(s_dw.hit, ev->x, ev->y);
            return;
        }
        s_dw.hit = DH_NONE;
    }
    const int down = s_dw.page == DP_MEDIA ? 1 : s_dw.page == DP_SRC ? -1 : 0;  // (the list of the sources is above)
    if (down && dy * down >= px(DW_SIDE) && abs(dy) > abs(dx)) {
        dw_slide_to(s_dw.page == DP_MEDIA ? DP_SRC : DP_MEDIA, true, down);
        s_dw.l0 = ev->y;
        s_dw.vel = 0;
        return;
    }
    if (-dy >= px(DW_UP) && -dy > abs(dx) && (!notes || s_dw.y0 >= Y(385))) {
        s_dw.down = false;
        if (notes) {
            const input_event_t up = {.kind = IN_UP, .x = (int16_t)s_dw.x0, .y = (int16_t)s_dw.y0, .t_ms = ev->t_ms};
            nround_input(&up);
        }
        panel_close();
    } else if (notes) {
        nround_input(ev);
    } else if (abs(dx) >= px(DW_SIDE) && abs(dx) > abs(dy)) {
        dw_slide(dx > 0 ? 1 : -1);
    }
}
static void dw_up(const input_event_t *ev)
{
    s_dw.down = false;
    const int h = s_dw.hit;
    s_press = -1;
    if (s_dw.drag) {
        s_dw.drag = false;
        s_dw.base = s_dw.off;
        const float vel = ev->t_ms - s_dw.lt > 90 ? 0 : s_dw.vel;  // (a finger that stopped gives no fling)
        s_dw.to = page_slide_goes(s_dw.off, 0, s_dw.lim, vel) ? s_dw.lim : 0;
        s_dw.at = tfn_now_ms();
    } else if (s_grab >= 0) {
        slider_end();
        s_grab = -1;
    } else if (s_dw.page == DP_NOTES) {
        nround_input(ev);
    } else if (!s_dw.moved && (h == DH_BRI || h == DH_VOL)) {
        dw_arc_at(h, ev->x, ev->y);
        slider_end();
    } else if (!s_dw.moved && h == dw_hit(ev->x, ev->y)) {
        dw_act(h);
    }
    s_dw.hit = DH_NONE;
}
static void dw_input(const input_event_t *ev)
{
    if (s_dw.slide && !s_dw.drag) {
        return;  // (the pages go to their place)
    }
    if (ev->kind == IN_DOWN) {
        dw_down(ev);
        if (s_dw.page == DP_NOTES) {
            nround_input(ev);
        }
    } else if (s_dw.down && ev->kind == IN_MOVE) {
        dw_move(ev);
    } else if (s_dw.down && ev->kind == IN_UP) {
        dw_up(ev);
    } else if ((ev->kind == IN_TAP || ev->kind == IN_LONG) && s_dw.page == DP_NOTES && !s_dw.drag) {
        nround_input(ev);
    }
}
#if BOARD_WHEEL
// w clicks of the knob. true = the page took them; else they are the VOLUME of the board
static bool dw_wheel(int w)
{
    return !s_dw.slide && (s_dw.page == DP_MEDIA || s_dw.page == DP_SRC) && md_turn(w);
}
#endif
// BACK: a notice to its list, the sources to the music, a side page to the one before it, the controls to the app
static void dw_back(void)
{
    if (s_dw.slide) {
        return;
    }
    if (s_dw.page == DP_NOTES && nround_back()) {
        return;
    }
    if (s_dw.page == DP_CTL) {
        panel_close();
    } else if (s_dw.page == DP_SRC) {
        dw_go(DP_MEDIA, true, -1);
    } else {
        dw_go(s_dw.page < DP_CTL ? DP_CTL : s_dw.page - 1, false, s_dw.page < DP_CTL ? -1 : 1);
    }
}

// ---------------------------------------------------------------- the frame
static void dw_draw(void)
{
    const int64_t now = tfn_now_ms();
    if (s_pst == PS_OPEN) {
        heap_caps_free(s_dw.sheet);
        s_dw.sheet = NULL;
        if (s_dw.slide) {
            const float dt = (float)(now - s_dw.at);
            s_dw.at = now;
            if (!s_dw.drag) {
                s_dw.off += (s_dw.to - s_dw.off) * (1.0f - expf(-dt / 55.0f));
                if (fabsf(s_dw.to - s_dw.off) < 1.5f) {
                    dw_arrive(s_dw.to == 0 ? s_dw.page : s_dw.other);
                }
            }
        }
        if (s_dw.slide) {
            const int o = (int)lroundf(s_dw.off);
            const int at = s_dw.lim > 0 ? o : o + (s_dw.vert ? gfx_h : gfx_w);
            (s_dw.vert ? page_slide_draw_v : page_slide_draw)(s_dw.left, s_dw.right, at);
        } else {
            dw_page(s_dw.page, now);
        }
        return;
    }
    // the sheet on its way: a disc that comes down over the picture of the app
    if (s_psnap && s_psnap_w == gfx_w && s_psnap_h == gfx_h) {
        memcpy(g_fb, s_psnap, (size_t)gfx_w * gfx_h * 2);
    } else {
        gfx_fill(theme_role(THEME_R_BG));
    }
    if (!s_dw.sheet && (s_dw.sheet = dw_pic())) {
        dw_into(s_dw.sheet, s_dw.page, now);
    }
    const int r = gfx_w / 2, oy = (int)lroundf(s_pan * gfx_h) - gfx_h;
    for (int j = -oy; s_dw.sheet && j < gfx_h; j++) {
        const int hw = rl_isqrt(r * r - (j - r) * (j - r));
        memcpy(&g_fb[(j + oy) * gfx_w + r - hw], &s_dw.sheet[j * gfx_w + r - hw], (size_t)hw * 4);
    }
}
