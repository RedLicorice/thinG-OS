// SETUP: the look of the categories (app_settings_cats.c has the model): the round carousel of the first level
// (carousel.h, the row of the round menu: the category big in the middle with its icon and name, its neighbours at the
// sides, the dots on the lower rim; a swipe moves, a tap or a push of the wheel opens), and the icons of the
// categories and of SETUP (libs/tficon: the look of the menu icons).
#include "app_settings_priv.h"
#include "carousel.h"
#include "theme.h"
#include "tfn/theme_text.h"  // (AMOLED NERO: the text in Lato)
#include "../libs/tficon/tficon.h"

static car_t s_car;  // the round carousel of the categories

// the carousel shows category c in the middle (the one of before, at the first level again)
void set_cats_focus(int c)
{
    int sel = 0;
    for (int i = 0; i < set_ncats; i++) {
        sel = set_cats[i] == c ? i : sel;
    }
    car_reset(&s_car, sel, set_ncats);
}

static void cat_tile(int i, int x, int y, int s, bool sel, void *ctx)
{
    (void)sel;
    (void)ctx;
    set_cat_icon(set_cats[i], x, y, s);
}

int set_cats_input(const input_event_t *ev)
{
    const int open = car_input(&s_car, ev, set_ncats);
    return open >= 0 ? set_cats[open] : -1;
}

// the wheel and the glide (dt: s); a push gives the category to open, else -1
int set_cats_update(float dt, int steps, int pushes)
{
    if (steps) {
        s_car.vel = 0;
        car_select(&s_car, s_car.sel + steps, set_ncats);
    }
    car_glide(&s_car, dt, set_ncats);
    return pushes && set_ncats ? set_cats[s_car.sel] : -1;
}

static bool about_fits(const char *s)
{
    return ui_text_w(&KF_LABEL, s) <= CAR_RS(300);
}

void set_cats_render(void)
{
    static const uint8_t TA[3] = {40, 60, 140};  // (the sky of the top level of the menu)
    const int cx = gfx_w / 2;
    car_sky(TA);
    car_rim(TA);
    ui_text_c(&KF_TEXT, cx, CAR_RS(84), "SETUP", theme_glass() ? THEME_MENU_ROUND_TEXT_SOFT : set_c_accent);
    car_tiles(&s_car, set_ncats, cat_tile, NULL);
    if (set_ncats) {
        const int base = car_name(set_cat_name(set_cats[s_car.sel]));
        char about[160];
        set_cat_about(set_cats[s_car.sel], about, sizeof about);
        set_words_fit(about, about_fits);
        ui_text_c(&KF_LABEL, cx, base + CAR_RS(22), about, THEME_MENU_ROUND_TEXT_SOFT);
    }
    car_dots(&s_car, set_ncats);
}

// ---------------------------------------------------------------- the icons

// a quad of a gear tooth at the angle a (half width hw at the root, ht at the tip)
static void icon_tooth(float cx, float cy, float a, float ri, float ro, float hw, float ht, uint16_t c)
{
    float ca = fcos(a), sa = fsin(a);
    float p[8] = {cx + ca * ri - sa * hw, cy + sa * ri + ca * hw, cx + ca * ro - sa * ht, cy + sa * ro + ca * ht,
                  cx + ca * ro + sa * ht, cy + sa * ro - ca * ht, cx + ca * ri + sa * hw, cy + sa * ri - ca * hw};
    tfi_convex(p, 4, c, 256);
}

// a big gear at (cx, cy) (u: the scale of the icon)
static void icon_gear(float cx, float cy, float u, float a0)
{
    for (int k = 0; k < 8; k++) {
        icon_tooth(cx, cy, a0 + k * 0.7854f, 20 * u, 28 * u, 5.6f * u, 4.2f * u, tfi_hex(0xc9d3e6));
    }
    tfi_disc(cx, cy, 21 * u, rgb(255, 255, 255), tfi_hex(0xaebad0), 256);
    tfi_disc(cx, cy, 9 * u, tfi_hex(0x4c5872), tfi_hex(0x8d99b0), 256);
    tfd_disc(cx, cy, 4 * u, tfi_hex(0xdfe6f2), 256);
}

// the menu icon of SETUP: a silver gear and a small orange gear that turn together (one tooth in 2 s)
void set_icon(int x, int y, int s)
{
    tfi_begin(x, y, s);
    tfi_tile(x, y, s, tfi_hex(0x6a8cff), tfi_hex(0x27349a));
    float u = s / 100.0f, ph = tfi_ph(2);
    // the small gear, lower right, turns the other way
    float gx = x + 70 * u, gy = y + 69 * u, ga = -ph * 1.0472f + 0.26f;
    for (int k = 0; k < 6; k++) {
        icon_tooth(gx, gy, ga + k * 1.0472f, 11.5f * u, 17.5f * u, 4.4f * u, 3.2f * u, tfi_hex(0xf28a1c));
    }
    tfi_disc(gx, gy, 12.5f * u, tfi_hex(0xffc76e), tfi_hex(0xf07812), 256);
    tfi_disc(gx, gy, 4.5f * u, tfi_hex(0x8a3d00), tfi_hex(0xc06018), 256);
    float cx = x + 42 * u, cy = y + 42 * u;
    icon_gear(cx, cy, u, ph * 0.7854f);
    tfi_spark(cx - 10 * u, cy - 12 * u, 3 * u, 160);
    tfi_end();
}

// DISPLAY: a sun (the brightness)
static void icon_display(float x, float y, float u)
{
    for (int k = 0; k < 8; k++) {
        const float a = k * 0.7854f, c = fcos(a), s = fsin(a);
        tfi_line(x + 50 * u + c * 25 * u, y + 50 * u + s * 25 * u, x + 50 * u + c * 35 * u, y + 50 * u + s * 35 * u,
                 6 * u, true, tfi_hex(0xffe9a8), 256);
    }
    tfi_disc(x + 50 * u, y + 50 * u, 17 * u, tfi_hex(0xfff3c4), tfi_hex(0xffb52e), 256);
    tfi_spark(x + 44 * u, y + 43 * u, 3 * u, 200);
}

// SOUND: a speaker and two waves
static void icon_sound(float x, float y, float u)
{
    const uint16_t w = rgb(255, 255, 255);
    const float body[8] = {x + 22 * u, y + 40 * u, x + 36 * u, y + 40 * u,
                           x + 36 * u, y + 60 * u, x + 22 * u, y + 60 * u};
    const float cone[8] = {x + 34 * u, y + 40 * u, x + 54 * u, y + 24 * u,
                           x + 54 * u, y + 76 * u, x + 34 * u, y + 60 * u};
    tfi_convex(body, 4, w, 256);
    tfi_convex(cone, 4, w, 256);
    tfi_arc(x + 56 * u, y + 50 * u, 12 * u, 5 * u, -0.9f, 0.9f, w, 230);
    tfi_arc(x + 56 * u, y + 50 * u, 24 * u, 5 * u, -0.9f, 0.9f, w, 200);
}

// CONNECT: the WiFi waves
static void icon_connect(float x, float y, float u)
{
    const uint16_t w = rgb(255, 255, 255);
    for (int k = 0; k < 3; k++) {
        tfi_arc(x + 50 * u, y + 72 * u, (16 + 14 * k) * u, 7 * u, -2.36f, -0.785f, w, 256 - 30 * k);
    }
    tfi_disc(x + 50 * u, y + 72 * u, 6 * u, w, tfi_hex(0xd8fff4), 256);
}

// NOTIFICATIONS: a bell
static void icon_notify(float x, float y, float u)
{
    const uint16_t w = rgb(255, 255, 255);
    const float bell[8] = {x + 30 * u, y + 44 * u, x + 70 * u, y + 44 * u,
                           x + 78 * u, y + 68 * u, x + 22 * u, y + 68 * u};
    tfi_disc(x + 50 * u, y + 76 * u, 7 * u, tfi_hex(0xffe0a0), tfi_hex(0xf0a020), 256);
    tfi_disc(x + 50 * u, y + 44 * u, 20 * u, w, tfi_hex(0xffe4e4), 256);
    tfi_convex(bell, 4, w, 256);
    tfi_disc(x + 50 * u, y + 22 * u, 4 * u, w, w, 256);
}

// POWER & KEYS: the power sign
static void icon_power(float x, float y, float u)
{
    const uint16_t w = rgb(255, 255, 255);
    tfi_arc(x + 50 * u, y + 54 * u, 24 * u, 8 * u, -1.0f, 4.14f, w, 256);
    tfi_line(x + 50 * u, y + 20 * u, x + 50 * u, y + 50 * u, 8 * u, true, w, 256);
}

// SENSORS: a board that turns (the dial gestures, the tilt)
static void icon_sensors(float x, float y, float u)
{
    const uint16_t w = rgb(255, 255, 255);
    tfi_ring(x + 50 * u, y + 50 * u, 22 * u, 7 * u, w, 256);
    tfi_disc(x + 50 * u, y + 50 * u, 7 * u, w, tfi_hex(0xfff0c8), 256);
    tfi_arc(x + 50 * u, y + 50 * u, 36 * u, 5 * u, -2.6f, -1.6f, w, 210);
    tfi_arc(x + 50 * u, y + 50 * u, 36 * u, 5 * u, 0.55f, 1.55f, w, 210);
    const float tip1[6] = {x + 50 * u, y + 9 * u, x + 61 * u, y + 15 * u, x + 49 * u, y + 21 * u};
    const float tip2[6] = {x + 50 * u, y + 91 * u, x + 39 * u, y + 85 * u, x + 51 * u, y + 79 * u};
    tfi_convex(tip1, 3, w, 210);
    tfi_convex(tip2, 3, w, 210);
}

// CLOCK: a clock face at 10:10
static void icon_clock(float x, float y, float u)
{
    const uint16_t w = rgb(255, 255, 255);
    tfi_ring(x + 50 * u, y + 50 * u, 28 * u, 7 * u, w, 256);
    tfi_line(x + 50 * u, y + 50 * u, x + 50 * u - 12 * u, y + 50 * u - 9 * u, 6 * u, true, w, 256);
    tfi_line(x + 50 * u, y + 50 * u, x + 50 * u + 15 * u, y + 50 * u - 12 * u, 5 * u, true, w, 256);
    tfi_disc(x + 50 * u, y + 50 * u, 5 * u, w, tfi_hex(0xfff0c8), 256);
}

// SYSTEM: a chip
static void icon_system(float x, float y, float u)
{
    const uint16_t w = rgb(255, 255, 255);
    for (int k = 0; k < 3; k++) {
        const float p = (38 + 12 * k) * u;
        tfi_line(x + p, y + 20 * u, x + p, y + 80 * u, 5 * u, true, tfi_hex(0xdfe6f2), 256);
        tfi_line(x + 20 * u, y + p, x + 80 * u, y + p, 5 * u, true, tfi_hex(0xdfe6f2), 256);
    }
    tfi_rbox((int)(x + 29 * u), (int)(y + 29 * u), (int)(42 * u), (int)(42 * u), (int)(7 * u), w, tfi_hex(0xc9d3e6),
             256);
    tfi_rbox((int)(x + 39 * u), (int)(y + 39 * u), (int)(22 * u), (int)(22 * u), (int)(4 * u), tfi_hex(0x4c5872),
             tfi_hex(0x8d99b0), 256);
}

void set_cat_icon(int c, int x, int y, int s)
{
    // the tile colours (top, bottom) and the symbol of each category
    static const uint32_t TOP[SC_N] = {0x4fb3ff, 0xc56bff, 0x37d6a8, 0xffb347, 0xff6b6b, 0x7ee06a, 0xffc04a, 0x9aa6b8};
    static const uint32_t BOT[SC_N] = {0x1d4fb8, 0x5a2196, 0x0f7a63, 0xe8430c, 0xb3262f, 0x2f8f2a, 0xc66a12, 0x3d4656};
    static void (*const SYM[SC_N])(float, float, float) = {icon_display, icon_sound, icon_connect, icon_clock,
                                                           icon_notify,  icon_power, icon_sensors, icon_system};
    if (c < 0 || c >= SC_N) {
        return;
    }
    tfi_begin(x, y, s);
    tfi_tile(x, y, s, tfi_hex(TOP[c]), tfi_hex(BOT[c]));
    SYM[c]((float)x, (float)y, s / 100.0f);
    tfi_end();
}
