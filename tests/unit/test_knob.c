// The unit test of the knob with a lever switch (main/knob_core.h): a recording of the contacts of a real knob, 4 steps
// to the right and 4 to the left, with the bounces and the touch of the other contact at each release; the speeds.
// Build and run: python tests/unit/run.py
#include "knob_core.h"
#include <stdio.h>
#include <string.h>

static int s_fail;
#define CHECK(c)                                                                                                       \
    do {                                                                                                               \
        if (!(c)) {                                                                                                    \
            printf("FAIL line %d: %s\n", __LINE__, #c);                                                                \
            s_fail++;                                                                                                  \
        }                                                                                                              \
    } while (0)

// the pin of the interrupt (1 = right), the levels of the left and of the right contact, the time since the last one (us)
static const struct {
    uint8_t pin, left, right;
    int us;
} EDGES[] = {
        {1, 1, 0, 21872530}, {1, 1, 1, 966800}, {0, 1, 1, 170}, {0, 1, 1, 0}, {0, 0, 1, 0}, {0, 0, 1, 10},
        {0, 0, 1, 70}, {0, 1, 1, 0}, {0, 0, 1, 0}, {0, 1, 1, 0}, {1, 1, 0, 1903810}, {1, 1, 1, 654170},
        {0, 1, 1, 160}, {0, 1, 1, 0}, {0, 1, 1, 0}, {0, 1, 1, 0}, {0, 0, 1, 0}, {0, 0, 1, 0},
        {0, 0, 1, 70}, {0, 1, 1, 20}, {1, 1, 0, 1542980}, {1, 1, 1, 1229380}, {1, 1, 1, 10}, {0, 0, 1, 160},
        {0, 0, 1, 20}, {0, 0, 1, 90}, {0, 1, 1, 0}, {1, 1, 0, 1504550}, {1, 1, 1, 684870}, {1, 1, 1, 10}, {0, 1, 1, 180}, {0, 0, 1, 30}, {0, 0, 1, 60}, {0, 1, 1, 10}, {0, 0, 1, 607850}, {0, 1, 1, 257040},
        {1, 1, 1, 240}, {1, 1, 1, 10}, {0, 0, 1, 458540}, {0, 1, 1, 293080}, {1, 1, 1, 240}, {1, 1, 1, 0},
        {0, 0, 1, 918140}, {0, 1, 1, 266180}, {1, 1, 1, 240}, {1, 1, 1, 0}, {0, 0, 1, 717870}, {0, 1, 1, 87970},
        {1, 1, 1, 250},
};

int main(void)
{
    knob_t k = {0};
    int64_t t = 0;
    int n = 0;
    char way[32] = "";
    for (unsigned i = 0; i < sizeof EDGES / sizeof EDGES[0]; i++) {
        t += EDGES[i].us;
        const bool low = (EDGES[i].pin ? EDGES[i].right : EDGES[i].left) == 0;
        if (knob_edge(&k, low, EDGES[i].left && EDGES[i].right, t) && n < 31) {
            way[n++] = EDGES[i].pin ? 'R' : 'L';
        }
    }
    CHECK(!strcmp(way, "RRRRLLLL"));
    // the first step after the start counts
    knob_t f = {0};
    CHECK(knob_edge(&f, true, false, 10));

    int rest = 0;
    CHECK(knob_rate(KNOB_RATE_DEF, 5, &rest) == 5 && knob_rate(KNOB_RATE_DEF, -2, &rest) == -2 && rest == 0);
    CHECK(knob_rate(1, 1, &rest) == 0 && knob_rate(1, 1, &rest) == 1 && rest == 0);
    CHECK(knob_rate(0, 2, &rest) == 0 && knob_rate(0, -1, &rest) == 0 && rest == -1);  // (a turn back starts again)
    CHECK(knob_rate(0, -5, &rest) == -2 && rest == 0);
    CHECK(knob_rate(4, -2, &rest) == -6 && rest == 0);
    puts(s_fail ? "knob: FAIL" : "knob: OK");
    return s_fail != 0;
}
