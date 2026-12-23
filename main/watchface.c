// THE WATCH FACE HOME (CONFIG_TFN_WATCHFACE, a round panel): the layer over the menu of standby.h is the watch face,
// the first screen of the board. The menu stays the app under it (the power rules of power.c see the menu).
// The task: the app task (main.c). The memory: two pictures of the frame during a slide, one small picture for each
// face in the edit mode (all PSRAM, freed at the end).
//
// - THE PAGES: a swipe to the right brings the notices (notify.h) from the left, a swipe to the left brings the menu
//   from the right; the page follows the finger, and a short or slow swipe goes back. In the menu, a swipe to the
//   right at its first item brings the face back; so does a swipe to the left in the notices. PWR: from an app, the
//   menu or the notices to the face; on the face it is the screen key.
// - IT SHOWS at the start, at each wake, when an app closes and after WF_IDLE_MS with no touch in the menu.
// - THE EDIT MODE: a long press makes the face smaller; a swipe (also of the same touch) brings the other faces; a tap
//   on a face takes it, the round key under it opens its settings (a list; a tap on a row gives its next value).
#include "sdkconfig.h"
#if CONFIG_TFN_WATCHFACE
#include "watchface_priv.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "app.h"
#include "audio.h"
#include "board.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "notify.h"
#include "standby.h"
#include "standby_priv.h"
#include "sysui.h"
#include "tfn_util.h"
#include "theme_text.h"
#include "clockcore/cclist.h"

static const char *TAG = "watchface";

#define WF_IDLE_MS 60000  // the menu with no touch this long: the face
#define SLIDE_PX   16     // the travel to the side that starts a slide
#define FLING      0.45f  // px/ms: a faster release goes on to the page
#define TH_PCT     60     // the size of a face in the edit mode (% of the frame)
#define ZOOM_MS    220

enum {
    ST_FACE,
    ST_SLIDE,  // two pages side by side
    ST_ZOOM,   // the face gets smaller (the edit mode opens) or bigger (a face is taken)
    ST_EDIT,
    ST_SET  // the settings of a face
};
typedef enum {
    PG_FACE,
    PG_NOTES,  // at the left of the face
    PG_MENU    // at the right of the face
} page_t;

static struct {
    bool on;  // the layer shows (the menu is the app)
    int st;
    int64_t next_at, last_at;  // ms: the next frame of the face; the last frame
    // the touch
    bool down, side;  // a finger is down; it moves the pages (or the faces of the edit mode)
    int x0, y0;
    float base;  // the place of the pages at the press
    float vel;   // px/ms
    int lx;      // the last x and its time
    int64_t lt;
    bool menu_edge;  // the menu has this touch, and it is at its first item
    // the slide
    page_t other;  // the page next to the face
    uint16_t *pic_face, *pic_other;
    float off;  // px: the face is off px to the right
    float to;   // where it goes when no finger holds it
    // the edit mode
    uint16_t *th[WF_FACES];
    float pos;  // the place in the row of the faces
    int sel;
    int64_t zoom_t;   // the start of the zoom
    bool zoom_out;    // the face gets smaller
    int64_t hand_at;  // the last touch in the edit mode
    ccl_t list;
    int list_w;
} s;

// ---------------------------------------------------------------- the pictures
static uint16_t *pic_new(void)
{
    return heap_caps_malloc((size_t)gfx_w * gfx_h * 2, MALLOC_CAP_SPIRAM);
}
static void pics_free(void)
{
    heap_caps_free(s.pic_face);
    heap_caps_free(s.pic_other);
    s.pic_face = s.pic_other = NULL;
}
static void thumbs_free(void)
{
    for (int i = 0; i < WF_FACES; i++) {
        heap_caps_free(s.th[i]);
        s.th[i] = NULL;
    }
}
static int th_size(void)
{
    return gfx_w * TH_PCT / 100;
}
static int th_step(void)
{
    return gfx_w * 66 / 100;
}
static int th_cy(void)
{
    return gfx_h * 45 / 100;
}

// ---------------------------------------------------------------- the slide
static float page_x(page_t p)  // the place of the face when the page p fills the screen
{
    return p == PG_NOTES ? (float)gfx_w : p == PG_MENU ? -(float)gfx_w : 0;
}
static void draw_into(uint16_t *buf, void (*draw)(int64_t now), int64_t now)
{
    uint16_t *const keep = g_fb;
    g_fb = buf;
    gfx_clip_reset();
    draw(now);
    g_fb = keep;
}
static void draw_menu(int64_t now)
{
    menu_redraw_all();
    app_menu.render(now);
}
static void draw_notes(int64_t now)
{
    (void)now;
    notify_center_paint();
}
// two pages side by side: the face and p; from: where the slide starts
static bool slide_start(page_t p, page_t from)
{
    const int64_t now = tfn_now_ms();
    pics_free();
    s.pic_face = pic_new();
    s.pic_other = pic_new();
    if (!s.pic_face || !s.pic_other) {
        pics_free();
        return false;
    }
    wff_draw(wff_face(), s.pic_face);
    draw_into(s.pic_other, p == PG_MENU ? draw_menu : draw_notes, now);
    s.other = p;
    s.off = s.to = page_x(from);
    s.on = true;
    s.st = ST_SLIDE;
    s.last_at = now;
    return true;
}
static void face_now(int64_t now)
{
    s.st = ST_FACE;
    s.next_at = 0;
    s.last_at = now;
}
// the page p with no slide
static void page_now(page_t p, int64_t now)
{
    pics_free();
    face_now(now);
    if (p == PG_MENU) {
        standby_hide();
    } else if (p == PG_NOTES) {
        notify_center_open();
    }
}
// the slide goes to its end by itself; from the page "from" when it is not on
static void slide_go(page_t p, page_t from, page_t to)
{
    if (s.st != ST_SLIDE && !slide_start(p, from)) {
        page_now(to, tfn_now_ms());  // (no memory for the pictures)
        return;
    }
    s.side = false;
    s.to = page_x(to);
    sfx_ui(SFX_TICK);
}
static void slide_step(int64_t now, float dt)
{
    if (s.side) {
        return;  // (the finger holds it)
    }
    s.off += (s.to - s.off) * (1.0f - expf(-dt / 55.0f));
    if (fabsf(s.to - s.off) < 1.5f) {
        page_now(s.to == 0 ? PG_FACE : s.other, now);
    }
}
static void slide_draw(void)
{
    int o = (int)lroundf(s.off);
    const int W = gfx_w;
    o = o > W ? W : o < -W ? -W : o;
    const uint16_t *a = s.pic_face, *b = s.pic_other;
    if (o < 0) {  // (the face is at the left of the other page)
        o += W;
        a = s.pic_other;
        b = s.pic_face;
    }
    // the first o columns: the end of the page b; then the start of the page a
    for (int y = 0; y < gfx_h; y++) {
        uint16_t *d = &g_fb[y * W];
        memcpy(d, &b[y * W + W - o], (size_t)o * 2);
        memcpy(d + o, &a[y * W], (size_t)(W - o) * 2);
    }
}
// the finger moves the pages; the limits: the face and the page at its side
static void slide_move(float dx)
{
    const float lim = page_x(s.other);
    const float lo = lim < 0 ? lim : 0, hi = lim > 0 ? lim : 0, o = s.base + dx;
    s.off = o < lo ? lo : o > hi ? hi : o;
}
static void slide_release(void)
{
    const float lim = page_x(s.other);
    bool page = fabsf(s.off) > gfx_w / 2.0f;
    if (fabsf(s.vel) > FLING) {
        page = s.vel * lim > 0;
    } else if (fabsf(s.off - s.base) > gfx_w * 0.3f) {  // (a slow move of a third of the screen goes on too)
        page = (s.off - s.base) * lim > 0;
    }
    s.to = page ? lim : 0;
    if (s.to != s.base) {
        sfx_ui(SFX_TICK);
    }
}

// ---------------------------------------------------------------- the edit mode
// a face in the small size: the mean of 2 x 2 points of its picture
static void thumb_make(int face, const uint16_t *pic)
{
    const int T = th_size(), W = gfx_w;
    if (!s.th[face]) {
        s.th[face] = heap_caps_malloc((size_t)T * T * 2, MALLOC_CAP_SPIRAM);
    }
    if (!s.th[face]) {
        return;
    }
    for (int y = 0; y < T; y++) {
        const uint16_t *r0 = &pic[(y * W / T) * W], *r1 = r0 + ((y * W / T) + 1 < W ? W : 0);
        for (int x = 0; x < T; x++) {
            const int sx = x * W / T, s1 = sx + 1 < W ? sx + 1 : sx;
            s.th[face][y * T + x] = ui_mix(ui_mix(r0[sx], r0[s1], 128), ui_mix(r1[sx], r1[s1], 128), 128);
        }
    }
}
static void thumb_draw_face(int face)
{
    uint16_t *pic = s.pic_other ? s.pic_other : (s.pic_other = pic_new());
    if (pic) {
        wff_draw(face, pic);
        thumb_make(face, pic);
    }
}
// a round picture of n x n points as a disc of diameter d in the middle (cx, cy)
static void disc_draw(const uint16_t *pic, int n, int cx, int cy, int d)
{
    const int step = (n << 16) / d, r = d / 2;
    for (int j = 0; j < d; j++) {
        const int y = cy - r + j, hw = rl_isqrt(r * r - (j - r) * (j - r));
        if (y < 0 || y >= gfx_h || !hw) {
            continue;
        }
        const uint16_t *src = &pic[((j * step) >> 16) * n];
        int x0 = cx - hw, x1 = cx + hw;
        x0 = x0 < 0 ? 0 : x0;
        x1 = x1 > gfx_w ? gfx_w : x1;
        uint16_t *dst = &g_fb[y * gfx_w];
        if (d == n && x1 > x0) {
            memcpy(&dst[x0], &src[x0 - (cx - r)], (size_t)(x1 - x0) * 2);
            continue;
        }
        for (int x = x0, u = (x0 - (cx - r)) * step; x < x1; x++, u += step) {
            dst[x] = src[u >> 16];
        }
    }
}
static void zoom_start(bool out, int64_t now)
{
    if (!s.pic_face && !(s.pic_face = pic_new())) {
        thumbs_free();
        face_now(now);
        return;
    }
    wff_draw(out ? wff_face() : s.sel, s.pic_face);
    s.st = ST_ZOOM;
    s.zoom_out = out;
    s.zoom_t = now;
    s.last_at = now;
}
static void edit_open(int64_t now)
{
    s.sel = wff_face();
    s.pos = (float)s.sel;
    s.hand_at = now;
    s.side = false;
    zoom_start(true, now);
    sfx_ui(SFX_CLICK);
}
// a face is taken: it grows to the whole screen
static void edit_take(int64_t now)
{
    wff_choose(s.sel);
    s.pos = (float)s.sel;
    zoom_start(false, now);
    sfx_ui(SFX_COIN);
}
static void zoom_draw(int64_t now)
{
    float k = (float)(now - s.zoom_t) / ZOOM_MS;
    k = k > 1 ? 1 : k;
    const bool end = k >= 1;
    k = k * k * (3 - 2 * k);
    k = s.zoom_out ? k : 1 - k;  // (0 = the whole screen, 1 = the size of the edit mode)
    const int d = gfx_w - (int)((gfx_w - th_size()) * k);
    gfx_fill(theme_role(THEME_R_BG));
    disc_draw(s.pic_face, gfx_w, gfx_w / 2, gfx_h / 2 - (int)((gfx_h / 2 - th_cy()) * k), d);
    if (!end) {
        return;
    }
    if (s.zoom_out) {
        thumb_make(s.sel, s.pic_face);
        s.st = ST_EDIT;
        s.base = s.pos;  // (the finger of the long press can go on: a swipe)
        s.x0 = s.lx;
    } else {
        thumbs_free();
        pics_free();
        face_now(now);
    }
}
static void key_geo(int *x, int *y, int *r)  // the key of the settings
{
    *x = gfx_w / 2;
    *y = gfx_h * 91 / 100;
    *r = gfx_w * 55 / 1000;
}
static void edit_draw(float dt)
{
    const int T = th_size(), cy = th_cy(), cx = gfx_w / 2;
    if (!s.down) {
        s.pos += ((float)s.sel - s.pos) * (1.0f - expf(-dt / 60.0f));
    }
    gfx_fill(theme_role(THEME_R_BG));
    for (int i = 0; i < WF_FACES; i++) {
        const int x = cx + (int)lroundf(((float)i - s.pos) * (float)th_step());
        if (x + T / 2 <= 0 || x - T / 2 >= gfx_w) {
            continue;
        }
        if (s.th[i]) {
            disc_draw(s.th[i], T, x, cy, T);
        }
        ui_ring(x, cy, T / 2 + 3, 3, theme_role(i == s.sel ? THEME_R_GOLD : THEME_R_STROKE), 255);
    }
    ui_text_c(&KF_BIG, cx, cy + T / 2 + gfx_h * 85 / 1000, wff_name(s.sel), theme_role(THEME_R_TEXT));
    int kx, ky, kr;
    key_geo(&kx, &ky, &kr);
    theme_glass_box(kx - kr, ky - kr, 2 * kr, 2 * kr, kr, THEME_GLASS_KEY);
    // two sliders: the settings
    for (int i = 0; i < 2; i++) {
        const int y = ky - kr / 4 + i * kr / 2, w = kr * 11 / 10;
        ui_rrect(kx - w / 2, y - 1, w, 3, 1, theme_role(THEME_R_TEXT));
        ui_circle(kx + (i ? -w / 5 : w / 5), y, kr / 6, theme_role(THEME_R_GOLD), 255);
    }
    // the pictures of the other faces, one in each frame (a face whose still part is not in its file takes 1 s)
    for (int i = 0; i < WF_FACES; i++) {
        if (!s.th[i]) {
            thumb_draw_face(i);
            break;
        }
    }
}
static void edit_select(int i)
{
    i = i < 0 ? 0 : i >= WF_FACES ? WF_FACES - 1 : i;
    if (i != s.sel) {
        s.sel = i;
        sfx_ui(SFX_TICK);
    }
}

// ---------------------------------------------------------------- the settings of a face
static void set_open(void)
{
    const int rh = gfx_h * 17 / 100;
    ccl_open(&s.list, wff_rows(s.sel), rh, gfx_h * 20 / 100, gfx_h * 95 / 100, 1);
    s.st = ST_SET;
    sfx_ui(SFX_CLICK);
}
static void set_close(void)
{
    thumb_draw_face(s.sel);
    s.st = ST_EDIT;
    s.down = false;
    sfx_ui(SFX_BACK);
}
static void set_draw(void)
{
    const ccl_t *l = &s.list;
    const uint16_t bg = theme_role(THEME_R_BG);
    gfx_fill(bg);
    for (int i = 0; i < l->n; i++) {
        const int y = ccl_row_y(l, i), h = l->rh - 8;
        if (y + h <= l->top || y >= l->bot) {
            continue;
        }
        int x, w;
        ccl_row_box(l, y, h, 16, &x, &w);
        theme_glass_box(x, y, w, h, h / 2, i == ccl_focus(l) ? THEME_GLASS_KEY : THEME_GLASS_CARD);
        const char *name;
        char val[24];
        uint16_t sw;
        wff_row(s.sel, i, &name, val, sizeof val, &sw);
        const int base = y + h / 2 + KF_NAME.asc / 2, vw = ui_text_w(&KF_NAME, val);
        if (ui_text_w(&KF_NAME, name) + vw + h > w) {  // (a narrow row near the rim: the name only)
            ui_text_c(&KF_NAME, x + w / 2, base, name, theme_role(THEME_R_TEXT));
            continue;
        }
        ui_text(&KF_NAME, x + h / 3 + 6, base, name, theme_role(THEME_R_TEXT));
        ui_text(&KF_NAME, x + w - h / 3 - 6 - vw, base, val, sw ? sw : theme_role(THEME_R_GOLD));
        if (sw) {
            ui_circle(x + w - h / 3 - 24 - vw, y + h / 2, 9, sw, 255);
        }
    }
    gfx_fill_rect(0, 0, gfx_w, l->top, bg);
    ui_text_c(&KF_LABEL, gfx_w / 2, l->top - 40, "< BACK", theme_role(THEME_R_TEXT_2));
    ui_text_c(&KF_NAME, gfx_w / 2, l->top - 14, wff_name(s.sel), theme_role(THEME_R_GOLD));
}
static void set_input(const input_event_t *ev)
{
    const int r = ccl_input(&s.list, ev);
    if (r == CCL_SWIPE_R || (r == CCL_TAP && s.list.tap_y < s.list.top)) {
        set_close();
    } else if (r == CCL_TAP && s.list.tap_row >= 0) {
        wff_row_next(s.sel, s.list.tap_row);
        sfx_ui(SFX_CLICK);
    }
}

// ---------------------------------------------------------------- the touches
static void track(const input_event_t *ev)
{
    const int64_t dt = ev->t_ms - s.lt;
    if (dt > 0) {
        const float v = (float)(ev->x - s.lx) / (float)dt;
        s.vel = dt > 90 ? 0 : s.vel * 0.4f + v * 0.6f;  // (a finger that stopped gives no fling)
        s.lt = ev->t_ms;
        s.lx = ev->x;
    }
}
static void press(const input_event_t *ev)
{
    s.down = true;
    s.side = false;
    s.x0 = s.lx = ev->x;
    s.y0 = ev->y;
    s.lt = ev->t_ms;
    s.vel = 0;
}
// a move to the side: true at the point where it starts
static bool side_starts(const input_event_t *ev)
{
    const int dx = abs(ev->x - s.x0);
    return s.down && !s.side && dx > SLIDE_PX && dx * 2 > abs(ev->y - s.y0) * 3;
}
static void face_input(const input_event_t *ev)
{
    if (ev->kind == IN_LONG && !s.side) {
        edit_open(tfn_now_ms());
    } else if (ev->kind == IN_TAP) {
        wff_light(tfn_now_ms());
        s.next_at = 0;
    } else if (ev->kind == IN_MOVE && side_starts(ev)) {
        const page_t p = ev->x > s.x0 ? PG_NOTES : PG_MENU;
        input_tap_cancel();
        if (!slide_start(p, PG_FACE)) {
            page_now(p, tfn_now_ms());
            return;
        }
        s.side = true;
        s.base = 0;
        s.x0 = ev->x;
    }
}
static void slide_input(const input_event_t *ev)
{
    if (ev->kind == IN_DOWN) {  // (a finger catches the moving pages)
        s.side = true;
        s.base = s.off;
    } else if (ev->kind == IN_MOVE && s.side) {
        slide_move((float)(ev->x - s.x0));
    } else if (ev->kind == IN_UP && s.side) {
        slide_move((float)(ev->x - s.x0));
        s.side = false;
        slide_release();
    }
}
static void edit_input(const input_event_t *ev)
{
    s.hand_at = tfn_now_ms();
    if (ev->kind == IN_DOWN) {
        s.base = s.pos;
    } else if (ev->kind == IN_MOVE && s.down) {
        if (!s.side && abs(ev->x - s.x0) > SLIDE_PX) {
            s.side = true;
            input_tap_cancel();
        }
        if (s.side) {
            const float p = s.base - (float)(ev->x - s.x0) / (float)th_step();
            s.pos = p < -0.3f ? -0.3f : p > WF_FACES - 0.7f ? WF_FACES - 0.7f : p;
            edit_select((int)lroundf(s.pos));
        }
    } else if (ev->kind == IN_UP && s.side) {
        s.side = false;
        if (fabsf(s.vel) > FLING) {
            edit_select((int)lroundf(s.base) + (s.vel < 0 ? 1 : -1));
        }
    } else if (ev->kind == IN_TAP) {
        int kx, ky, kr;
        key_geo(&kx, &ky, &kr);
        if (rl_hit(ev->x, ev->y, kx, ky, kr + 8)) {
            set_open();
            return;
        }
        const int i = (int)lroundf(s.pos + (float)(ev->x - gfx_w / 2) / (float)th_step());
        if (i == s.sel) {
            edit_take(tfn_now_ms());
        } else {
            edit_select(i);
        }
    }
}
// the menu has the touch: a swipe to the right at its first item takes it over
static bool menu_input(const input_event_t *ev)
{
    if (ev->kind == IN_DOWN) {
        press(ev);
        s.menu_edge = app_current() == &app_menu && menu_at_start();
        return false;
    }
    if (ev->kind != IN_MOVE) {
        s.menu_edge = s.menu_edge && ev->kind != IN_UP;
        return false;
    }
    if (!s.menu_edge || !side_starts(ev)) {
        return false;
    }
    s.menu_edge = false;
    if (ev->x < s.x0) {
        return false;
    }
    menu_touch_drop();
    input_tap_cancel();
    return standby_grab(true, ev);
}

bool standby_input(const input_event_t *ev)
{
    if (!standby_on()) {
        return menu_input(ev);
    }
    if (ev->kind == IN_DOWN) {
        press(ev);
    } else if (ev->kind == IN_MOVE || ev->kind == IN_UP) {
        track(ev);
    }
    switch (s.st) {
    case ST_FACE:
        face_input(ev);
        break;
    case ST_SLIDE:
        slide_input(ev);
        break;
    case ST_EDIT:
        edit_input(ev);
        break;
    case ST_SET:
        s.hand_at = tfn_now_ms();
        set_input(ev);
        break;
    default:
        break;
    }
    if (ev->kind == IN_UP) {
        s.down = false;
    }
    return true;
}

// ---------------------------------------------------------------- the layer (standby.h)
void standby_init(void)
{
    sb_data_init();  // (the weather of the line under the time)
    wff_init();
}

bool standby_on(void)
{
    return s.on && app_current() == &app_menu;
}

// the edit mode and a slide end at once
static void stop_all(void)
{
    pics_free();
    thumbs_free();
    s.down = s.side = false;
}

void standby_show(int64_t now)
{
    if (app_current() != &app_menu) {
        return;
    }
    stop_all();
    s.on = true;
    face_now(now);
}

void standby_hide(void)
{
    stop_all();
    s.on = false;
    menu_redraw_all();
}

void standby_wake(int64_t now)
{
    if (app_current() == &app_menu) {
        notify_center_close();
        standby_show(now);
    }
}

void standby_home(int64_t now)
{
    standby_show(now);
}

bool standby_busy(void)
{
    return standby_on() && (s.st == ST_SLIDE || s.st == ST_ZOOM || s.side);
}

bool standby_back(void)
{
    const int64_t now = tfn_now_ms();
    switch (s.st) {
    case ST_SET:
        set_close();
        return true;
    case ST_EDIT:
        edit_take(now);
        return true;
    case ST_SLIDE:
        slide_go(s.other, s.other, PG_FACE);
        return true;
    case ST_ZOOM:
        return true;
    default:
        return false;
    }
}

bool standby_return(bool from_menu)
{
    if (app_current() != &app_menu) {
        return false;
    }
    const page_t p = from_menu ? PG_MENU : PG_NOTES;
    slide_go(p, p, PG_FACE);
    if (!from_menu) {
        notify_center_close();  // (its picture slides out)
    }
    return true;
}

bool standby_grab(bool from_menu, const input_event_t *ev)
{
    const page_t p = from_menu ? PG_MENU : PG_NOTES;
    if (app_current() != &app_menu) {
        return false;
    }
    if (!slide_start(p, p)) {
        page_now(PG_FACE, tfn_now_ms());
        s.on = true;
        notify_center_close();
        return true;
    }
    notify_center_close();
    press(ev);
    s.side = true;
    s.base = s.off;
    return true;
}

void standby_tick(int64_t now, int screen, int64_t hand_at)
{
    sb_data_tick(now, screen > 0);
    if (app_current() != &app_menu) {
        if (s.on) {
            standby_hide();
        }
        return;
    }
    if (sysui_panel_on()) {
        s.down = false;  // (the finger pulls the settings panel over the face)
        return;
    }
    if (!s.on && screen > 0 && now - hand_at >= WF_IDLE_MS && !notify_center_on() && !sysui_active()) {
        standby_show(now);
    }
    if (s.on && (s.st == ST_EDIT || s.st == ST_SET) && now - s.hand_at >= WF_IDLE_MS) {
        standby_show(now);  // (nobody edits: the face)
    }
}

bool standby_skip(int64_t now)
{
    if (!standby_on() || s.st != ST_FACE || s.down || sysui_panel_on() || notify_center_on() || notify_banner_on() ||
        sysui_active()) {
        return false;
    }
    return now < s.next_at;
}

void standby_draw(int64_t now)
{
    float dt = (float)(now - s.last_at);
    dt = dt > 60 ? 60 : dt;
    s.last_at = now;
    if (s.st == ST_SLIDE) {
        slide_step(now, dt);
    }
    switch (s.st) {
    case ST_SLIDE:
        slide_draw();
        break;
    case ST_ZOOM:
        zoom_draw(now);
        break;
    case ST_EDIT:
        edit_draw(dt);
        break;
    case ST_SET:
        ccl_update(&s.list, now);
        set_draw();
        break;
    default:
        if (notify_center_on()) {
            notify_draw(now);  // (the slide to the notices ended in this frame)
        } else if (!s.on) {
            draw_menu(now);  // (and to the menu)
        } else {
            const int face = wff_face();
            wff_draw(face, NULL);
            s.next_at = now + wff_period(face);
        }
        break;
    }
}

// the console "standby": show, menu, notes, edit (the console task asks, the app task does it)
static char s_ask[8];
static void console_do(void)
{
    if (!strcmp(s_ask, "show")) {
        app_open(&app_menu);  // (the menu opens with the face over it)
        app_screen_wake();
    } else if (app_current() == &app_menu && !strcmp(s_ask, "menu")) {
        slide_go(PG_MENU, PG_FACE, PG_MENU);
    } else if (app_current() == &app_menu && !strcmp(s_ask, "notes")) {
        slide_go(PG_NOTES, PG_FACE, PG_NOTES);
    } else if (standby_on() && !strcmp(s_ask, "edit")) {
        edit_open(tfn_now_ms());
    }
}
void standby_console(char *args)
{
    const char *a = strtok(args, " \t\r\n");
    const int64_t now = tfn_now_ms();
    if (a) {
        snprintf(s_ask, sizeof s_ask, "%s", a);
        app_task_call(console_do);
    }
    static const char *const ST[] = {"FACE", "SLIDE", "ZOOM", "EDIT", "SETTINGS"};
    ESP_LOGI(TAG, "%s, %s, face %s; the next frame in %d ms", standby_on() ? "shows" : "off", ST[s.st],
             wff_name(wff_face()), (int)(s.next_at - now));
}
#endif
