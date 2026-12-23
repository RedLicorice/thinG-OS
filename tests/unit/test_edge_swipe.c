// The unit test of the edge swipes of the watch (main/edge_swipe_core.h).
// Build and run: python tests/unit/run.py
#include "edge_swipe_core.h"
#include <stdio.h>

static int s_fail;
#define CHECK(c)                                                                                                       \
    do {                                                                                                               \
        if (!(c)) {                                                                                                    \
            printf("FAIL line %d: %s\n", __LINE__, #c);                                                                \
            s_fail++;                                                                                                  \
        }                                                                                                              \
    } while (0)

#define N 466
static edge_swipe_t s;
static es_result_t ev(input_kind_t k, int x, int y, int64_t t)
{
    const input_event_t e = {.kind = k, .x = (int16_t)x, .y = (int16_t)y, .t_ms = t};
    return es_event(&s, &e, N, N, true, true);
}

int main(void)
{
    // the edges of the circle
    CHECK(es_side(10, 233, N, N, true) == ES_BACK && es_side(233, 455, N, N, true) == ES_HOME);
    CHECK(es_side(233, 10, N, N, true) == ES_NO && es_side(455, 233, N, N, true) == ES_NO);
    CHECK(es_side(233, 233, N, N, true) == ES_NO && es_side(60, 233, N, N, true) == ES_NO);
    CHECK(es_side(45, 330, N, N, true) == ES_BACK && es_side(130, 430, N, N, true) == ES_HOME);
    CHECK(es_side(10, 100, 320, 240, false) == ES_BACK && es_side(100, 230, 320, 240, false) == ES_HOME);
    // back: the first events are the app's, then the swipe takes the touch and acts at the lift
    CHECK(ev(IN_DOWN, 12, 233, 0) == ES_APP);
    CHECK(ev(IN_MOVE, 22, 234, 20) == ES_APP);
    CHECK(ev(IN_MOVE, 40, 236, 40) == ES_TOOK && s.own && s.side == ES_BACK);
    CHECK(ev(IN_MOVE, 90, 240, 80) == ES_MINE);
    CHECK(ev(IN_UP, 90, 240, 90) == ES_ACT && s.in == 0 && s.side == ES_BACK);
    CHECK(ev(IN_TAP, 90, 240, 91) == ES_MINE);
    // home; the finger goes back to the edge: nothing
    CHECK(ev(IN_DOWN, 233, 455, 1000) == ES_APP && ev(IN_MOVE, 233, 430, 1040) == ES_TOOK);
    CHECK(ev(IN_MOVE, 235, 300, 1100) == ES_MINE && ev(IN_UP, 235, 440, 1300) == ES_MINE);
    // a tap, a slow drag, a drag along the edge and a swipe from the middle are the app's
    CHECK(ev(IN_DOWN, 12, 233, 2000) == ES_APP && ev(IN_UP, 12, 233, 2050) == ES_APP);
    CHECK(ev(IN_TAP, 12, 233, 2051) == ES_APP);
    CHECK(ev(IN_DOWN, 12, 233, 3000) == ES_APP && ev(IN_MOVE, 60, 233, 3400) == ES_APP);
    CHECK(ev(IN_MOVE, 120, 233, 3410) == ES_APP && ev(IN_UP, 120, 233, 3420) == ES_APP);
    CHECK(ev(IN_DOWN, 12, 200, 4000) == ES_APP && ev(IN_MOVE, 16, 240, 4050) == ES_APP);
    CHECK(ev(IN_MOVE, 90, 260, 4100) == ES_APP);
    CHECK(ev(IN_DOWN, 200, 233, 5000) == ES_APP && ev(IN_MOVE, 300, 233, 5050) == ES_APP);
    // not allowed (the panel, TOUCH LAB)
    const input_event_t d = {.kind = IN_DOWN, .x = 12, .y = 233};
    CHECK(es_event(&s, &d, N, N, true, false) == ES_APP && ev(IN_MOVE, 60, 233, 40) == ES_APP);
    printf("test_edge_swipe: %s\n", s_fail ? "FAIL" : "ok");
    return s_fail != 0;
}
