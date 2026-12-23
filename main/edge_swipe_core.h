#pragma once
// THE EDGE SWIPES of the watch (CONFIG_TFN_WATCHFACE), the pure part (edge_swipe.inc; tests/unit/test_edge_swipe.c):
// - from the left edge to the right: BACK (the short push of PWR);
// - from the bottom edge up: HOME (the watch face).
// Only a touch that starts at the edge and goes inwards ES_TAKE px in ES_WIN ms (more inwards than along the edge) is a
// swipe. Before that each event is the app's, not late: a game, a slider or a list that starts elsewhere sees no change.
// The swipe acts at the lift, ES_GO px or more from its start: a finger that goes back to the edge stops it.
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include "tfn/input.h"

#define ES_EDGE 36   // px: the start zone, from the rim (3.4 mm)
#define ES_TAKE 18   // px inwards: the swipe takes the touch (less than the side swipe of a list, CCL_SWIPE_PX)
#define ES_GO   56   // px inwards at the lift: it acts (5.3 mm)
#define ES_WIN  320  // ms from the press to ES_TAKE (less than LONG_PRESS_MS: the app gets no IN_LONG)

typedef enum {
    ES_NO,
    ES_BACK,
    ES_HOME
} es_side_t;
typedef enum {
    ES_APP,   // the event is the app's
    ES_TOOK,  // the swipe takes the touch now: the app needs an IN_UP at x0, y0; this event is not the app's
    ES_MINE,  // the event is the swipe's
    ES_ACT,   // the lift of a good swipe: do side
} es_result_t;
typedef struct {
    es_side_t side;  // the edge of this touch (ES_NO: not a swipe)
    bool own;        // the swipe has the touch
    int x0, y0, in;  // the press, the way inwards now (0 after the lift)
    int64_t t0;
} edge_swipe_t;

// The edge at a point of the frame w x h: the rim of the circle on a round frame (its left and bottom quarters), else
// the left and the bottom side.
static inline es_side_t es_side(int x, int y, int w, int h, bool round)
{
    if (!round) {
        return x < ES_EDGE ? ES_BACK : y >= h - ES_EDGE ? ES_HOME : ES_NO;
    }
    const int dx = x - w / 2, dy = y - h / 2, r = w / 2 - ES_EDGE;
    if (dx * dx + dy * dy < r * r) {
        return ES_NO;
    }
    return -dx > abs(dy) ? ES_BACK : dy > abs(dx) ? ES_HOME : ES_NO;
}

// One touch event; allow: a swipe can start now.
static inline es_result_t es_event(edge_swipe_t *s, const input_event_t *ev, int w, int h, bool round, bool allow)
{
    if (ev->kind == IN_DOWN) {
        *s = (edge_swipe_t){.x0 = ev->x, .y0 = ev->y, .t0 = ev->t_ms};
        s->side = allow ? es_side(ev->x, ev->y, w, h, round) : ES_NO;
        return ES_APP;
    }
    if (s->side == ES_NO || ev->kind == IN_KEY) {
        return ES_APP;
    }
    const int dx = ev->x - s->x0, up = s->y0 - ev->y;
    s->in = s->side == ES_BACK ? dx : up;
    if (s->own) {
        if (ev->kind == IN_MOVE) {
            return ES_MINE;
        }
        // the lift; own stays until the next press (an IN_TAP of this touch is not the app's)
        const bool act = ev->kind == IN_UP && s->in >= ES_GO;
        s->in = 0;
        return act ? ES_ACT : ES_MINE;
    }
    const int along = abs(s->side == ES_BACK ? up : dx);
    if (ev->kind != IN_MOVE || ev->t_ms - s->t0 > ES_WIN || along > ES_TAKE + s->in) {
        s->side = ES_NO;
        return ES_APP;
    }
    if (s->in >= ES_TAKE && 2 * s->in >= 3 * along) {
        s->own = true;
        return ES_TOOK;
    }
    return ES_APP;
}
