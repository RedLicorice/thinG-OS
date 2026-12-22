#pragma once
// cclist: the round list of the clock pages (the CLOCK app on a round panel, SETUP > CLOCK > TIME ZONE on all boards).
// One header with static functions (each source file that includes it has its own copy; no ABI names).
//
// THE LIST: rows of one height in a band of the screen, a momentum scroll (libs/kscroll). On a round panel the list is
// a wheel: the row in the middle of the band is the focus (the list snaps a row to the middle, as the round list of
// SETUP), the first row can come to the middle, and each row is as wide as the circle at its far edge (rl_row of
// libs/rndlay). A flat frame: the rows from the top of the band, as wide as the frame.
// THE TOUCH: a drag up or down scrolls; a tap gives the row under the finger (and its point); a swipe to the side
// gives its direction (the pages of CLOCK, or BACK). The tap of a touch that stopped a glide does not count.
//
// Use: ccl_open() when the list opens; ccl_input() in input(); ccl_update() in update(); ccl_row_y() and ccl_row_box()
// when it draws; ccl_set_n() when the count changes.
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include "kscroll/kscroll.h"
#include "rndlay/rndlay.h"
#include "tfn/gfx.h"
#include "tfn/input.h"

enum {
    CCL_NONE,
    CCL_TAP,      // a tap: ccl_t.tap_row (-1 = not on a row), tap_x, tap_y
    CCL_SWIPE_L,  // a swipe to the left (the finger went left)
    CCL_SWIPE_R,  // a swipe to the right
    CCL_LONG,     // a long press: tap_row, tap_x, tap_y
};
#define CCL_SWIPE_PX 30  // the side travel that makes a swipe (3 x the tap limit)

typedef struct {
    kscroll_t ks;
    int n, rh;         // the rows and their height
    int top, bot;      // the band of the list on the screen
    bool wheel;        // a round panel: the focus row in the middle (see above)
    bool touch, side;  // a finger is down; its move is a swipe to the side
    int x0, y0, xl;
    int tap_row, tap_x, tap_y;
} ccl_t;

static inline float ccl__max(const ccl_t *l)
{
    const int m = l->wheel ? (l->n - 1) * l->rh : l->n * l->rh - (l->bot - l->top);
    return m > 0 ? (float)m : 0.0f;
}
// a new count of rows (the position stays in the list)
static inline void ccl_set_n(ccl_t *l, int n)
{
    l->n = n < 0 ? 0 : n;
    ks_set_max(&l->ks, ccl__max(l));
}
// open the list: n rows of height rh in the band top .. bot; row first at the focus (or at the top)
static inline void ccl_open(ccl_t *l, int n, int rh, int top, int bot, int first)
{
    l->rh = rh > 1 ? rh : 1;
    l->top = top;
    l->bot = bot;
    l->wheel = gfx_round();
    l->touch = l->side = false;
    ks_init(&l->ks, (float)(bot - top), 0);
    if (l->wheel) {
        ks_set_snap(&l->ks, (float)l->rh);
    }
    ccl_set_n(l, n);
    ks_jump(&l->ks, (float)(first > 0 ? first * l->rh : 0));
}
// a flat list also on a round panel (rows from the top of the band, no snap): call it after ccl_open
static inline void ccl_flat(ccl_t *l)
{
    l->wheel = false;
    ks_set_snap(&l->ks, 0);
    ccl_set_n(l, l->n);
}
// the top of row i on the screen now
static inline int ccl_row_y(const ccl_t *l, int i)
{
    const int base = l->wheel ? (l->top + l->bot) / 2 - l->rh / 2 : l->top;
    return base + i * l->rh - ks_ipos(&l->ks);
}
// the row at the screen row y (-1 = none)
static inline int ccl_row_at(const ccl_t *l, int y)
{
    if (y < l->top || y >= l->bot) {
        return -1;
    }
    const int base = l->wheel ? (l->top + l->bot) / 2 - l->rh / 2 : l->top;
    const int d = y - base + ks_ipos(&l->ks);
    const int i = d >= 0 ? d / l->rh : -1;
    return i >= 0 && i < l->n ? i : -1;
}
// the focus row (the wheel: the row in the middle; a flat list: the top row)
static inline int ccl_focus(const ccl_t *l)
{
    const int i = (ks_ipos(&l->ks) + l->rh / 2) / l->rh;
    return l->n ? (i < 0 ? 0 : i >= l->n ? l->n - 1 : i) : -1;
}
// the box of a row with its top at y and its height h: its left edge and its width (the wheel: the chord of the
// circle at its far edge, m px inside the rim; a flat list: the frame less m at each side)
static inline void ccl_row_box(const ccl_t *l, int y, int h, int m, int *x, int *w)
{
    if (l->wheel) {
        rl_t_row(y, h, l->top, l->bot, m, x, w);
        return;
    }
    *x = m;
    *w = gfx_w - 2 * m;
}
// a touch event: CCL_* (see above)
static inline int ccl_input(ccl_t *l, const input_event_t *ev)
{
    switch (ev->kind) {
    case IN_DOWN:
        l->touch = true;
        l->side = false;
        l->x0 = l->xl = ev->x;
        l->y0 = ev->y;
        ks_down(&l->ks, (float)ev->y, ev->t_ms);
        break;
    case IN_MOVE:
        l->xl = ev->x;
        if (!l->side && !ks_dragging(&l->ks) && abs(ev->x - l->x0) > CCL_SWIPE_PX &&
            abs(ev->x - l->x0) > 2 * abs(ev->y - l->y0)) {
            l->side = true;
            input_tap_cancel();
        }
        if (!l->side && ks_move(&l->ks, (float)ev->y, ev->t_ms)) {
            input_tap_cancel();  // (a scroll: no tap on a row at the lift)
        }
        break;
    case IN_UP:
        l->touch = false;
        ks_up(&l->ks, ev->t_ms);
        if (l->side) {
            l->side = false;
            return l->xl < l->x0 ? CCL_SWIPE_L : CCL_SWIPE_R;
        }
        break;
    case IN_TAP:
    case IN_LONG:
        if (!ks_tap_ok(&l->ks) || l->side) {
            break;
        }
        l->tap_x = ev->x;
        l->tap_y = ev->y;
        l->tap_row = ccl_row_at(l, ev->y);
        return ev->kind == IN_TAP ? CCL_TAP : CCL_LONG;
    default:
        break;
    }
    return CCL_NONE;
}
// each frame: the glide, the snap; true while it moves
static inline bool ccl_update(ccl_t *l, int64_t now)
{
    return ks_update(&l->ks, now);
}
