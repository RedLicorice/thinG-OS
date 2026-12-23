// The unit test of the labels of the radar of ORB RADAR (apps_gos/orbradar/orb_lbl.c): the order of the places (right,
// left, above, below, then the others), the obstacles, the edge of the circle, a label with no place (dropped, or the first place in
// the circle when it must show), a crowd of blips round the user (no label covers another one, a blip or the user).
// Build and run: python tests/unit/run.py
#include <stdio.h>
#include "../../apps_gos/orbradar/orb_lbl.h"

static int s_fail;
#define CHECK(c)                                                                                                       \
    do {                                                                                                               \
        if (!(c)) {                                                                                                    \
            printf("FAIL line %d: %s\n", __LINE__, #c);                                                                \
            s_fail++;                                                                                                  \
        }                                                                                                              \
    } while (0)

static bool over(ol_box_t a, ol_box_t b)
{
    return a.x0 < b.x1 && b.x0 < a.x1 && a.y0 < b.y1 && b.y0 < a.y1;
}

static ol_box_t blip(float x, float y, float r)
{
    return (ol_box_t){x - r, y - r, x + r, y + r};
}

static void test_order(void)
{
    ol_set_t s;
    ol_box_t b;
    ol_init(&s, 233, 233, 227);
    CHECK(ol_place(&s, 233, 233, 10, 60, 17, false, &b) && b.x0 == 233 + 10 + OL_GAP);  // (right)
    CHECK(ol_place(&s, 233, 233, 10, 60, 17, false, &b) && b.x1 == 233 - 10 - OL_GAP);  // (left: the right is taken)
    CHECK(ol_place(&s, 233, 233, 10, 60, 17, false, &b) && b.y1 == 233 - 10 - OL_GAP);  // (above)
    CHECK(ol_place(&s, 233, 233, 10, 60, 17, false, &b) && b.y0 == 233 + 10 + OL_GAP);  // (below)
    ol_box_t got[OL_TRIES];
    int n = 0;
    while (n < OL_TRIES && ol_place(&s, 233, 233, 10, 60, 17, false, &got[n])) {  // (the other places, until none)
        n++;
    }
    CHECK(n >= 2 && n <= OL_TRIES - 4);
    for (int i = 0; i < n; i++) {
        for (int j = 0; j < i; j++) {
            CHECK(!over(got[i], got[j]));
        }
    }
    CHECK(!ol_place(&s, 233, 233, 10, 60, 17, false, &b));  // (no place: dropped)
    CHECK(ol_place(&s, 233, 233, 10, 60, 17, true, &b) && b.x0 == 233 + 10 + OL_GAP);   // (must: the first place)
}

static void test_edge(void)
{
    // a blip near the right rim: its label goes left (the right is out of the circle); near the bottom rim: not below
    ol_set_t s;
    ol_box_t b;
    ol_init(&s, 233, 233, 227);
    CHECK(ol_place(&s, 440, 233, 10, 80, 17, false, &b) && b.x1 == 440 - 10 - OL_GAP);
    CHECK(ol_place(&s, 233, 445, 8, 200, 17, false, &b) && b.y1 <= 445 - 8);
    CHECK(!ol_place(&s, 233, 5, 8, 400, 17, true, &b));  // (nothing fits in the circle: none, also when it must)
}

static void test_crowd(void)
{
    // 12 blips close round the user, the user and the title as obstacles: each placed label is free of all of them
    ol_set_t s;
    ol_box_t lab[12], ob[16];
    int nl = 0, no = 0;
    ol_init(&s, 233, 233, 227);
    ob[no++] = (ol_box_t){217, 217, 249, 245};  // (the user)
    ob[no++] = (ol_box_t){153, 50, 313, 106};   // (the title)
    float bx[12], by[12];
    for (int i = 0; i < 12; i++) {
        bx[i] = 233 + (float)((i * 37) % 70) - 35;
        by[i] = 233 + (float)((i * 53) % 90) - 45;
        ob[no++] = blip(bx[i], by[i], 10);
        if (no == 16) {
            break;
        }
    }
    for (int k = 0; k < no; k++) {
        CHECK(ol_busy(&s, ob[k]));
    }
    for (int i = 0; i < 12; i++) {
        ol_box_t b;
        if (ol_place(&s, bx[i], by[i], 10, 110, 17, false, &b)) {
            lab[nl++] = b;
        }
    }
    CHECK(nl >= 4);  // (the crowd still gets some labels)
    for (int i = 0; i < nl; i++) {
        for (int k = 0; k < no; k++) {
            CHECK(!over(lab[i], ob[k]));
        }
        for (int j = 0; j < i; j++) {
            CHECK(!over(lab[i], lab[j]));
        }
    }
    printf("test_orb_lbl: a crowd of 12 blips: %d labels placed\n", nl);
}

int main(void)
{
    test_order();
    test_edge();
    test_crowd();
    if (s_fail) {
        printf("test_orb_lbl: %d FAILED\n", s_fail);
        return 1;
    }
    printf("test_orb_lbl: OK\n");
    return 0;
}
