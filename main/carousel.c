// THE ROUND CAROUSEL (carousel.h): the touch, the glide and the look of the row of the round menu, shared by the menu
// and SETUP.
#include "carousel.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "audio.h"
#include "gfx.h"
#include "haptic.h"
#include "kfont.h"
#include "uikit.h"
#include "tfn/theme.h"
#include "tfn/theme_text.h"  // (AMOLED NERO: the text in Lato)

// the glide after a swipe: the speed of the finger at the release (items/s) goes on and slows down
#define CAR_GLIDE_MIN   2.5f   // a slower release: no glide (the row stops at the nearest item)
#define CAR_GLIDE_MAX   40.0f  // the fastest glide
#define CAR_GLIDE_FRICT 1.8f   // the part of the speed that goes in each second (a glide goes about v / 1.8 items)
#define CAR_GLIDE_END   1.2f   // below this speed the row goes to the nearest item

static void hist_add(car_t *c, int64_t t, float pos)
{
    if (c->h_n == 0 || fabsf(pos - c->h_pos[(c->h_n - 1) % CAR_HIST]) > 0.001f) {
        c->v_t = t;
    }
    c->h_pos[c->h_n % CAR_HIST] = pos;
    c->h_t[c->h_n % CAR_HIST] = t;
    c->h_n++;
}

// The speed of the finger (items/s): the move in the 100 ms before its last move (the samples after it, when the
// finger rested at the end, do not count; a touch read and a finger step can have other rhythms).
static float hist_speed(const car_t *c)
{
    int last = c->h_n - 1;
    while (last > 0 && last > c->h_n - CAR_HIST && c->h_t[last % CAR_HIST] > c->v_t) {
        last--;
    }
    int old = last;
    while (old > 0 && old > c->h_n - CAR_HIST && c->h_t[last % CAR_HIST] - c->h_t[(old - 1) % CAR_HIST] <= 100) {
        old--;
    }
    const int64_t dt = c->h_t[last % CAR_HIST] - c->h_t[old % CAR_HIST];
    return dt >= 20 ? (c->h_pos[last % CAR_HIST] - c->h_pos[old % CAR_HIST]) * 1000.0f / (float)dt : 0;
}

void car_reset(car_t *c, int sel, int n)
{
    c->sel = sel > n - 1 ? n - 1 : sel;
    c->sel = c->sel < 0 ? 0 : c->sel;
    c->pos = (float)c->sel;
    c->touch = c->drag = false;
    c->vel = 0;
}

void car_select(car_t *c, int i, int n)
{
    if (i < 0) {
        i = 0;
    }
    if (i > n - 1) {
        i = n - 1;
    }
    if (i != c->sel) {
        sfx_tone(2400, 2400, 6, W_SQUARE, 18);
        haptic_ui();  // (a tick of the motor at each step: TOUCH VIBRATION)
    }
    c->sel = i;
}

void car_geom(const car_t *c, int i, int *x, int *y, int *s)
{
    float u = i - c->pos, a = fabsf(u);
    float sz = a < 1.0f ? CAR_BIG - (CAR_BIG - CAR_SMALL) * a : CAR_SMALL - (a - 1.0f) * 10.0f;
    float cx = gfx_w / 2 + (a < 1.0f ? u * CAR_SPAN : (u > 0 ? 1.0f : -1.0f) * (CAR_SPAN + (a - 1.0f) * 62.0f));
    float cy = CAR_CY + a * a * 14.0f;
    *s = (int)sz;
    *x = (int)(cx - sz / 2);
    *y = (int)(cy - sz / 2);
}

int car_item_at(const car_t *c, int x, int y, int n)
{
    int best = -1;
    for (int i = 0; i < n; i++) {
        int ix, iy, s;
        car_geom(c, i, &ix, &iy, &s);
        if (fabsf(i - c->pos) > 1.7f) {
            continue;
        }
        if (x >= ix - 8 && x < ix + s + 8 && y >= iy - 8 && y < iy + s + 8) {
            if (best < 0 || fabsf(i - c->pos) < fabsf(best - c->pos)) {
                best = i;
            }
        }
    }
    return best;
}

int car_input(car_t *c, const input_event_t *ev, int n)
{
    switch (ev->kind) {
    case IN_DOWN:
        c->touch = true;
        c->drag = false;
        c->hold_done = false;
        c->x0 = ev->x;
        c->pos0 = c->pos;
        c->down_t = ev->t_ms;
        c->press = car_item_at(c, ev->x, ev->y, n);
        c->caught = fabsf(c->vel) > CAR_GLIDE_END;  // (a touch stops the glide)
        c->vel = 0;
        c->h_n = 0;
        hist_add(c, ev->t_ms, c->pos);
        break;
    case IN_MOVE:
        if (!c->touch) {
            break;
        }
        if (!c->drag && abs(ev->x - c->x0) > CAR_DRAG_PX) {
            c->drag = true;
        }
        if (c->drag) {
            c->pos = c->pos0 - (ev->x - c->x0) / (float)CAR_SPAN;
            if (c->pos < -0.4f) {
                c->pos = -0.4f;
            }
            if (c->pos > n - 0.6f) {
                c->pos = n - 0.6f;
            }
            car_select(c, (int)roundf(c->pos), n);
            hist_add(c, ev->t_ms, c->pos);
        }
        break;
    case IN_UP:
        c->touch = false;
        // a fast release (the finger moved in the last 120 ms; the release comes 40 ms after the last contact): the
        // row glides on
        if (c->drag && ev->t_ms - c->v_t < 120) {
            const float v = hist_speed(c);
            if (fabsf(v) >= CAR_GLIDE_MIN) {
                c->vel = v > CAR_GLIDE_MAX ? CAR_GLIDE_MAX : v < -CAR_GLIDE_MAX ? -CAR_GLIDE_MAX : v;
            }
        }
        break;
    case IN_TAP: {
        // the tile under the mean point of the touch (the edge of a thumb touches first: not the point of IN_DOWN)
        if (c->drag || c->hold_done || c->caught) {
            break;
        }
        int i = car_item_at(c, ev->x, ev->y, n);
        if (i >= 0 && i == c->sel) {
            return i;
        }
        if (i >= 0) {
            car_select(c, i, n);
        }
        break;
    }
    default:
        break;
    }
    return -1;
}

void car_glide(car_t *c, float dt, int n)
{
    if (!c->touch && c->vel != 0) {
        // the glide: the row rolls on, each item gives its tick, the speed goes down; at the ends it stops
        c->pos += c->vel * dt;
        const float f = CAR_GLIDE_FRICT * dt;
        c->vel *= 1.0f - (f > 0.9f ? 0.9f : f);
        if (c->pos <= 0 || c->pos >= n - 1) {
            c->pos = c->pos <= 0 ? 0 : (float)(n - 1);
            c->vel = 0;
        }
        if (fabsf(c->vel) < CAR_GLIDE_END) {
            c->vel = 0;  // (the next frames go to the nearest item)
        }
        car_select(c, (int)roundf(c->pos), n);
    } else if (!c->touch) {
        float k = 14.0f * dt;
        c->pos += (c->sel - c->pos) * (k > 1 ? 1 : k);
    }
}

// ---------------------------------------------------------------- the look

static uint8_t s_ta[3] = {40, 60, 140};  // the colour of the sky now (car_sky)
static uint16_t sky_at(int y)
{
    if (theme_glass()) {
        return theme_role(THEME_R_BG);  // (AMOLED NERO: true black)
    }
    int k = abs(y - CAR_CY) * 255 / gfx_h;
    return rgb((uint8_t)((s_ta[0] * (255 - k) / 255) / 4 + 6), (uint8_t)((s_ta[1] * (255 - k) / 255) / 4 + 8),
               (uint8_t)((s_ta[2] * (255 - k) / 255) / 3 + 22));
}

void car_sky(const uint8_t ta[3])
{
    int cx = gfx_w / 2, cy = gfx_h / 2;
    memcpy(s_ta, ta, 3);
    if (theme_glass()) {
        // AMOLED NERO: the sky is true black (the pixels are off), with the thin glass edge of the circle
        gfx_fill(theme_role(THEME_R_BG));
        ui_ring(gfx_w / 2, gfx_h / 2, gfx_w / 2 - 2, 1, theme_role(THEME_R_STROKE), 255);
        return;
    }
    // the sky: rings of colour from the middle out
    for (int y = 0; y < gfx_h; y += 4) {
        int k = abs(y - CAR_CY) * 255 / gfx_h;
        uint8_t r = (uint8_t)((ta[0] * (255 - k) / 255) / 4 + 6), g = (uint8_t)((ta[1] * (255 - k) / 255) / 4 + 8),
                b = (uint8_t)((ta[2] * (255 - k) / 255) / 3 + 22);
        // (only the circle shows: the part of the band in it; the band row nearest the middle is the widest)
        const int dy = y + 2 < cy ? cy - (y + 4)
                       : y > cy   ? y - cy
                                  : 0,
                  hw = dy < cx ? (int)sqrtf((float)(cx * cx - dy * dy)) + 2 : 0;
        if (hw > 0) {
            gfx_fill_rect(cx - hw, y, 2 * hw, 4, rgb(r, g, b));
        }
    }
}

void car_rim(const uint8_t ta[3])
{
    // the rim: a thin ring in the colour of the sky
    if (!theme_glass()) {
        gfx_ring(gfx_w / 2, gfx_h / 2, gfx_w / 2, gfx_w / 2 - 3, rgb(ta[0] / 2 + 40, ta[1] / 2 + 40, ta[2] / 2 + 60));
    }
}

// round corners of radius r on the square tile at (x, y), size s: the parts out of the arcs get the colour c (c = 0:
// the sky of each row)
static void corners(int x, int y, int s, int r, uint16_t c)
{
    for (int k = 0; k < r; k++) {
        const float dy = r - k - 0.5f;
        const int cut = r - (int)(sqrtf((float)(r * r) - dy * dy) + 0.5f);
        if (cut <= 0) {
            continue;
        }
        const int yt = y + k, yb = y + s - 1 - k;
        gfx_fill_rect(x, yt, cut, 1, c ? c : sky_at(yt));
        gfx_fill_rect(x + s - cut, yt, cut, 1, c ? c : sky_at(yt));
        gfx_fill_rect(x, yb, cut, 1, c ? c : sky_at(yb));
        gfx_fill_rect(x + s - cut, yb, cut, 1, c ? c : sky_at(yb));
    }
}

void car_tile_glow(int x, int y, int s, bool sel)
{
    const int rr = s / 6;  // the radius of the corners
    if (sel && !theme_glass()) {
        // the glow and the ring of the selected tile (the corners of the tile get the colour of the ring)
        // (only the bands out of the tile: the tile covers the middle; the full boxes cost 25 ms a frame)
        ui_rrect_band(x - 12, y - 12, s + 24, s + 24, rr + 12, THEME_MENU_ROUND_ACCENT, 40, 12);
        ui_rrect_band(x - 7, y - 7, s + 14, s + 14, rr + 7, THEME_MENU_ROUND_ACCENT, 70, 7);
        ui_rrect_band(x - 4, y - 4, s + 8, s + 8, rr + 4, THEME_MENU_ROUND_ACCENT, 255, 4);
    }
}

void car_tile_edge(int x, int y, int s, bool sel)
{
    const int rr = s / 6;
    if (!sel) {
        gfx_darken_rect(x, y, s, s, 1);
    }
    if (theme_glass()) {
        // AMOLED NERO: round corners on black, then a thin gold edge with a soft gold glow (the selected card)
        corners(x, y, s, rr, 0);
        if (sel) {
            if (theme_id() == THEME_AMOLED_NERO) {  // (LCD NIGHT has no glow)
                theme_glass_ring(x, y, s, s, rr, 12, THEME_MENU_ROUND_ACCENT, 26);
                theme_glass_ring(x, y, s, s, rr, 6, THEME_MENU_ROUND_ACCENT, 40);
            }
            theme_glass_ring(x, y, s, s, rr, 3, THEME_MENU_ROUND_ACCENT, 255);
        }
        return;
    }
    corners(x, y, s, rr, sel ? THEME_MENU_ROUND_ACCENT : 0);
}

void car_tiles(const car_t *c, int n, void (*tile)(int i, int x, int y, int s, bool sel, void *ctx), void *ctx)
{
    // the tiles: the far ones first
    int order[64], m = 0;
    for (int i = 0; i < n && m < 64; i++) {
        if (fabsf(i - c->pos) <= 1.7f) {
            order[m++] = i;
        }
    }
    for (int a = 0; a < m; a++) {
        for (int b = a + 1; b < m; b++) {
            if (fabsf(order[b] - c->pos) > fabsf(order[a] - c->pos)) {
                int t = order[a];
                order[a] = order[b];
                order[b] = t;
            }
        }
    }
    for (int k = 0; k < m; k++) {
        int i = order[k], x, y, s;
        car_geom(c, i, &x, &y, &s);
        const bool sel = i == c->sel && fabsf(i - c->pos) < 0.5f;
        car_tile_glow(x, y, s, sel);
        tile(i, x, y, s, sel, ctx);
        car_tile_edge(x, y, s, sel);
    }
}

int car_name(const char *name)
{
    const kfont_t *f = ui_text_w(&KF_BIG, name) <= CAR_RS(300) ? &KF_BIG : &KF_NAME;
    const int base = CAR_CY + CAR_BIG / 2 + CAR_RS(16) + f->asc;
    ui_text_c(f, gfx_w / 2, base, name, THEME_MENU_ROUND_TEXT);
    return base;
}

void car_dots(const car_t *c, int n)
{
    const int cx = gfx_w / 2, cy = gfx_h / 2;
    if (n > 12) {
        // (many items: the dots would run together) a thin arc of 100 degrees and one bright dot at the place
        const float span = 100.0f, rr = gfx_w / 2 - 14;
        for (float deg = 90.0f - span / 2; deg <= 90.0f + span / 2; deg += 1.0f) {
            const float rad = deg * 0.0174533f;
            gfx_fill_rect(cx + (int)(fcos(rad) * rr), cy + (int)(fsin(rad) * rr), 2, 2, THEME_MENU_ROUND_RIM);
        }
        const float deg = 90.0f + span / 2 - span * c->pos / (n - 1), rad = deg * 0.0174533f;
        ui_circle(cx + (int)(fcos(rad) * rr), cy + (int)(fsin(rad) * rr), 6, THEME_MENU_ROUND_ACCENT, 255);
    } else if (n > 1) {
        float span = (n - 1) * 7.0f;
        if (span > 120.0f) {
            span = 120.0f;
        }
        float step = span / (n - 1);
        for (int i = 0; i < n; i++) {
            float deg = 90.0f + span / 2 - i * step;  // from the left to the right along the bottom
            float rad = deg * 0.0174533f, rr = gfx_w / 2 - 14;
            int px = cx + (int)(fcos(rad) * rr), py = cy + (int)(fsin(rad) * rr);
            bool on = i == c->sel;
            gfx_fill_circle(px, py, on ? 5 : 2, on ? THEME_MENU_ROUND_ACCENT : THEME_MENU_ROUND_DOT);
        }
    }
}
