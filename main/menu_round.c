// The menu on a round panel: the carousel of the Watcher and the 1.75C.
#include "clock_text.h"
#include "app_menu_priv.h"

// The menu on a round panel (gfx_round(): the SenseCAP Watcher).
//
// One item is big in the middle; its neighbours sit on a low curve at the sides. A row of dots on
// the lower rim shows the place in the level. The wheel moves the selection (a tick each step), a
// push of the wheel opens the item, a hold of the wheel goes up one level (main.c, menu_back()).
// Touch: a swipe moves the row, a tap on the middle item opens it, a tap on a side item selects
// it, a hold on the middle app = favorite on / off.

// (the menu has APP_ROUND_HI: the frame is 466 x 466 on the AMOLED-1.75C, 412 x 412 on the Watcher; the
// sizes below are for 412 and RS() scales them to the frame; the row itself is carousel.c)
#define RS(v)     CAR_RS(v)
#define R_CY      CAR_CY
#define R_TIME_Y  RS(76)   // the baseline of the time (KF_TITLE), like a watch face
#define R_TITLE_Y RS(100)  // the baseline of the title (the name of the level, KF_LABEL)
#define R_UP_BASE 49       // (not used: the path of the parents goes before the title)

#include "mfont.h"  // (the small lines: the Rubik face is easier to read than the 8 px letters)
#include <time.h>
#include "alarm.h"
#include "tz.h"
#include "tfn/theme.h"
#include "tfn/theme_text.h"  // (AMOLED NERO: the text in Lato)
#include "haptic.h"
#include "carousel.h"
// the path of the parents fits in the circle at R_UP_BASE
static bool r_up_fits(const char *s)
{
    return ui_text_w(&KF_LABEL, s) <= RS(170);
}

car_t men_car;                    // the row (carousel.h)
static int s_rsel_of[G_MAX + 2];  // the selection of each level (the favorites = G_MAX, the top level = G_MAX + 1)

static int rlevel_slot(void)
{
    return men_level < 0 ? G_MAX + 1 : men_level;
}

void men_r_clamp(void)
{
    if (men_car.sel > men_n_items - 1) {
        men_car.sel = men_n_items - 1;
    }
    if (men_car.sel < 0) {
        men_car.sel = 0;
    }
}

// After a level change (go_level, build_items): the group we left (up), the selection that this level had, or its
// first app.
void men_r_level_changed(int from_level)
{
    int up = -1;
    for (int i = 0; i < men_n_items; i++) {
        if (men_items[i].kind == IT_CAT && from_level >= 0 && men_items[i].cat == from_level) {
            up = i;  // the group we left
        }
    }
    if (up >= 0) {
        men_car.sel = up;
    } else if (men_level >= 0) {
        men_car.sel = s_rsel_of[rlevel_slot()];
        if (men_car.sel == 0 && men_n_items > 1) {
            men_car.sel = 1;  // not BACK: the first app
        }
    } else {
        men_car.sel = 0;
    }
    men_r_clamp();
    car_reset(&men_car, men_car.sel, men_n_items);
}

// The menu opens again (from an app): the item stays, the animation starts there.
void men_r_enter(void)
{
    men_r_clamp();
    car_reset(&men_car, men_car.sel, men_n_items);
}

bool menu_at_start(void)
{
    return gfx_round() && men_level < 0 && men_car.sel == 0 && men_car.pos < 0.3f && !men_home_active();
}

void menu_touch_drop(void)
{
    car_reset(&men_car, men_car.sel, men_n_items);
}

static void r_select(int i)
{
    car_select(&men_car, i, men_n_items);
    s_rsel_of[rlevel_slot()] = men_car.sel;
}

static void r_open(int i)
{
    s_rsel_of[rlevel_slot()] = i;
    men_open_item(i);  // a group: go_level() calls r_level_changed()
}

void men_round_input(const input_event_t *ev)
{
    const int open = car_input(&men_car, ev, men_n_items);
    s_rsel_of[rlevel_slot()] = men_car.sel;
    if (open >= 0) {
        r_open(open);
    }
}

void men_round_update(int64_t now, float dt)
{
    int d = input_wheel();
    if (d && men_n_items) {
        men_car.vel = 0;
        r_select(men_car.sel + d);
    }
    if (input_wheel_presses() && men_n_items) {
        r_open(men_car.sel);
    }
    // HOME 2.0 (menu_home.c): a hold on an app or a group opens its sheet; a hold on the background, the edit mode
    if (men_car.touch && !men_car.drag && !men_car.hold_done && now - men_car.down_t >= HOLD_MS) {
        if (men_car.press >= 0 && men_car.press < men_n_items) {
            if (men_home_hold_item(men_car.press, men_level)) {
                men_car.hold_done = true;
                men_car.sel = men_car.press;
                men_r_clamp();
                return;
            }
        } else {
            men_car.hold_done = true;
            men_home_hold_bg(men_car.down_t, men_car.x0, gfx_h / 2);
            return;
        }
    }
    car_glide(&men_car, dt, men_n_items);
    s_rsel_of[rlevel_slot()] = men_car.sel;
}

// the tile of the safe mode: a round arrow (a restart) on the warning colour
static void r_safe_tile(int x, int y, int s)
{
    const uint16_t bg = THEME_MENU_BAT_WARN, ink = THEME_MENU_FAV_EDGE;
    const float cx = (float)x + (float)s / 2, cy = (float)y + (float)s / 2, r = (float)s * 0.27f;
    ui_rrect(x, y, s, s, s / 6, bg);
    ui_ring((int)cx, (int)cy, (int)r, s / 11 + 1, ink, 255);
    const float gap[] = {cx,           cy, cx + r * 0.35f, cy - r * 1.7f, cx + r * 1.7f, cy - r * 1.7f, cx + r * 1.7f,
                         cy - r * 0.1f};
    men_fill_poly(gap, 4, bg);
    const float a = (float)s * 0.13f, hx = cx + r * 0.3f, hy = cy - r * 0.86f;
    const float head[] = {hx - a * 0.3f, hy - a, hx + a * 1.2f, hy + a * 0.1f, hx - a * 0.3f, hy + a * 1.2f};
    men_fill_poly(head, 3, ink);
}

// the content of the tile of item i (carousel.h: the glow and the edge are around it)
static void r_tile(int i, int x, int y, int s, bool sel, void *ctx)
{
    const int64_t now = *(const int64_t *)ctx;
    const item_t *it = &men_items[i];
    if (it->kind == IT_APP) {
        it->app->draw_icon(x, y, s);
        if (men_fav_index(it->app) >= 0) {
            int r = s / 9 + 4;
            men_star(x + s - r - 2, y + r + 2, r + 3, THEME_MENU_FAV_EDGE);
            men_star(x + s - r - 2, y + r + 2, r, THEME_MENU_FAV);
        }
        men_badge(it->app, x, y, s);
        if (sel && men_car.touch && !men_car.drag && men_car.press == i) {
            int64_t held = now - men_car.down_t;
            if (held >= HOLD_SHOW_MS) {
                int w = (int)((held - HOLD_SHOW_MS) * s / (HOLD_MS - HOLD_SHOW_MS));
                if (w > s) {
                    w = s;
                }
                gfx_fill_rect(x, y + s - 9, s, 9, THEME_MENU_HOLD_TRACK);
                gfx_fill_rect(x, y + s - 9, w, 9, THEME_MENU_HOLD_FILL);
            }
        }
    } else if (it->kind == IT_SAFE) {
        r_safe_tile(x, y, s);
    } else {
        gfx_clip_box(x, y, x + s, y + s);  // (the square frame of the group tile is out: the corners are round)
        men_draw_cat_tile(it->cat, x, y, s, false, it->kind == IT_BACK, sel);
        gfx_clip_box_off();
    }
}

static const char *r_name(int i)
{
    const item_t *it = &men_items[i];
    return it->kind == IT_APP    ? it->app->name
           : it->kind == IT_BACK ? "BACK"
           : it->kind == IT_SAFE ? "SAFE MODE"
                                 : men_gname(it->cat);
}

void men_round_render(int64_t now)
{
    int cx = gfx_w / 2;
    // the sky (the group colour mixed in), the stars, the rim
    uint8_t ta[3] = {40, 60, 140}, tb[3] = {10, 12, 32};
    if (men_level >= 0) {
        men_cat_colors(men_gstyle(men_level), ta, tb);
    }
    car_sky(ta);
    for (int i = 0; !theme_glass() && i < N_STARS; i++) {
        int sx = (int)(men_stars[i].x - now * men_stars[i].speed / 60 - men_car.pos * men_stars[i].speed * 12) % gfx_w;
        int sy = men_stars[i].y % gfx_h;
        if (sx < 0) {
            sx += gfx_w;
        }
        uint8_t v = men_stars[i].bright;
        gfx_fill_rect(sx, sy, men_stars[i].speed > 2 ? 2 : 1, 1, rgb(v, v, v + 40 > 255 ? 255 : v + 40));
    }
    car_rim(ta);

    // the top, like a watch face: the battery and the WiFi, the time (big), the title (the level; in a group in a group,
    // the path of its parents before it; the top level has no title, the time says enough)
    const char *title = men_level < 0 ? "" : men_gname(men_level);
    char up[96], line[160];
    men_level_path(men_level, true, up, sizeof up, r_up_fits);
    snprintf(line, sizeof line, "%s%s%s", up, up[0] ? "  >  " : "", title);
    men_draw_wifi(cx + RS(50), RS(24));  // (the round panel: the WiFi signal at the right of the battery)
    men_draw_battery(cx + RS(28), RS(24));
    static int64_t s_rclock_at = -100000;
    static char s_rclock[8] = "--:--";
    if (now - s_rclock_at >= 1000) {
        s_rclock_at = now;
        if (clock_time_ok()) {
            clock_text(s_rclock, sizeof s_rclock);
        }
    }
    ui_text_c(theme_kf_num(&KF_TITLE), cx, R_TIME_Y, s_rclock, THEME_MENU_ROUND_TEXT);
    ui_text_c(&KF_LABEL, cx, R_TITLE_Y, ui_text_w(&KF_LABEL, line) <= RS(230) ? line : title,
              theme_glass() ? THEME_MENU_ROUND_TEXT_SOFT : rgb(ta[0] / 2 + 125, ta[1] / 2 + 125, ta[2] / 2 + 125));

    car_tiles(&men_car, men_n_items, r_tile, &now);

    // the name of the selected item, under the middle tile (BACK: where it goes)
    if (men_n_items) {
        const int base = car_name(r_name(men_car.sel));
        if (men_items[men_car.sel].kind == IT_BACK) {
            char to[24];
            men_back_to(to, sizeof to);
            ui_text_c(&KF_LABEL, cx, base + RS(20), to, THEME_MENU_ROUND_TEXT_SOFT);
        } else if (men_items[men_car.sel].kind == IT_SAFE) {
            ui_text_c(&KF_LABEL, cx, base + RS(20), "TAP: RESTART WITH YOUR APPS", THEME_MENU_ROUND_TEXT_SOFT);
        }
    } else {
        ui_text_c(&KF_BIG, cx, R_CY + 8, "NO APPS", THEME_MENU_ROUND_EMPTY);
    }

    // the place in the level: dots on the lower rim (the selected one big)
    car_dots(&men_car, men_n_items);
    if (men_level == LV_FAV && men_n_items <= 1) {
        ui_text_c(&KF_LABEL, cx, gfx_h - RS(52), "HOLD AN ICON: FAVORITE", THEME_MENU_ROUND_HELP);
    }
#if BOARD_WHEEL
    else {
        ui_text_c(&KF_LABEL, cx, gfx_h - RS(52), BOARD_WHEEL_PUSH ? "TURN  PUSH: OPEN  HOLD: BACK" : "TURN  TAP: OPEN",
                  THEME_MENU_ROUND_HELP);
    }
#endif

    if (now - men_pop_at < POP_MS) {
        int w = ui_text_w(&KF_NAME, men_pop_text) + 32, h = 40;
        int px = (gfx_w - w) / 2, py = R_CY - h / 2;
        ui_rbox(px, py, w, h, 14, THEME_MENU_POP_BG, THEME_MENU_ROUND_ACCENT, 2);
        ui_text_c(&KF_NAME, cx, py + h / 2 + 6, men_pop_text, THEME_MENU_ROUND_POP_TEXT);
    }
}
