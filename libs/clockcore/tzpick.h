#pragma once
// tzpick: the page that picks a city of clockcore (its zone): SETUP > CLOCK > TIME ZONE and the city pages of the CLOCK
// app on a round panel. One header with static functions (no ABI names). The list is cclist.h: a wheel on a round
// panel (the city in the middle is the focus), a flat list in other frames. Each row: the name, the offset from UTC
// now; the city of now in the colour of the accent.
// THE TOUCH: a tap on a row picks it; BACK: a swipe to the right or a tap on the title (the top cap).
#include <stdbool.h>
#include <stdint.h>
#include "clockcore/cclist.h"
#include "clockcore/clockcore.h"
#include "tfn/kfont.h"
#include "tfn/uikit.h"

#define TZP_BACK (-2)  // tzp_input: BACK
#define TZP_NONE (-1)  // tzp_input: nothing

typedef struct {
    uint16_t bg, card, focus, text, dim, accent;
} tzp_style_t;

typedef struct {
    ccl_t l;
    int cur;  // the city of now (-1 = none: the list of WORLD shows no mark)
    bool he;  // the Hebrew names
} tzp_t;

// the height of the top cap (the title)
static inline int tzp_top(void)
{
    return gfx_round() ? gfx_h * 21 / 100 : 34;
}
static inline void tzp_open(tzp_t *p, int cur, bool he)
{
    p->cur = cur;
    p->he = he;
    const int rh = gfx_round() ? gfx_h * 15 / 100 : 40;
    ccl_open(&p->l, NCITY, rh, tzp_top(), gfx_round() ? gfx_h - gfx_h * 6 / 100 : gfx_h, cur < 0 ? 0 : cur);
}
// a touch: the city picked, TZP_BACK or TZP_NONE
static inline int tzp_input(tzp_t *p, const input_event_t *ev)
{
    const int r = ccl_input(&p->l, ev);
    if (r == CCL_SWIPE_R) {
        return TZP_BACK;
    }
    if (r == CCL_TAP) {
        return p->l.tap_y < tzp_top() ? TZP_BACK : p->l.tap_row >= 0 ? p->l.tap_row : TZP_NONE;
    }
    return TZP_NONE;
}
static inline bool tzp_update(tzp_t *p, int64_t now)
{
    return ccl_update(&p->l, now);
}
// the page: the title in the top cap, the rows (utc: the time now, for the offsets)
static inline void tzp_render(const tzp_t *p, const char *title, int64_t utc, const tzp_style_t *s)
{
    const ccl_t *l = &p->l;
    const int f = ccl_focus(l);
    gfx_fill(s->bg);
    char off[16];
    for (int i = 0; i < l->n; i++) {
        const int y = ccl_row_y(l, i);
        if (y + l->rh <= l->top || y >= l->bot) {
            continue;
        }
        int x, w;
        ccl_row_box(l, y, l->rh - 6, l->wheel ? 14 : 4, &x, &w);
        const bool hot = l->wheel ? i == f : false;
        ui_rrect(x, y, w, l->rh - 6, (l->rh - 6) / 2, hot ? s->focus : s->card);
        const int base = y + (l->rh - 6) / 2 + KF_NAME.asc / 2;
        const char *nm = CITIES[i].name[p->he ? 1 : 0];
        ccz_utc_text(CITIES[i].tz, utc, off, sizeof off);
        const int ow = ui_text_w(&KF_LABEL, off), nw = ui_text_w(&KF_NAME, nm);
        if (20 + nw + 14 + ow + 18 <= w) {  // (a narrow row near the rim: the name only)
            ui_text(&KF_LABEL, x + w - 18 - ow, base - 1, off, s->dim);
            ui_text(&KF_NAME, x + 20, base, nm, i == p->cur ? s->accent : s->text);
        } else {
            ui_text_c(&KF_NAME, x + w / 2, base, nm, i == p->cur ? s->accent : s->text);
        }
    }
    // the caps over the list: the title (a tap on it is BACK) and the rim at the bottom
    gfx_fill_rect(0, 0, gfx_w, l->top, s->bg);
    gfx_fill_rect(0, l->bot, gfx_w, gfx_h - l->bot, s->bg);
    char t[48];
    snprintf(t, sizeof t, "< %s", title);
    ui_text_c(&KF_NAME, gfx_w / 2, l->top - (l->wheel ? 18 : 11), t, s->accent);
    gfx_fill_rect(gfx_w / 2 - (l->wheel ? rl_half(l->top, 40) : gfx_w / 2), l->top - 1,
                  l->wheel ? 2 * rl_half(l->top, 40) : gfx_w, 1, s->card);
}
