// The unit test of the battery of a board that measures its supply (main/bat_rail.h): the plug in and out, a low USB, the
// estimate on the charger, a start on the USB, the trim of the scale.
// Build and run: python tests/unit/run.py
#include "bat_rail.h"
#include <stdio.h>

static int s_fail;
#define CHECK(c)                                                                                                       \
    do {                                                                                                               \
        if (!(c)) {                                                                                                    \
            printf("FAIL line %d: %s\n", __LINE__, #c);                                                                \
            s_fail++;                                                                                                  \
        }                                                                                                              \
    } while (0)

static int64_t s_t;

// a sample each 2 s for the time s
static void run(bat_rail_t *b, float mv, bool pc, int kept, int secs)
{
    for (int i = 0; i < secs; i += 2) {
        s_t += 2000000;
        bat_rail_sample(b, mv, pc, kept, s_t);
    }
}

int main(void)
{
    bat_rail_t b = {.pct = -1, .trim = 1};
    run(&b, 3700, false, 50, 2);
    CHECK(!b.usb && (int)b.pct == 30);
    // the plug goes in: the charge does not jump to the voltage of the USB, and it goes up slowly
    run(&b, 4620, false, 50, 2);
    CHECK(b.usb && (int)b.pct == 30);
    run(&b, 4580, false, 50, 900);
    CHECK(b.usb && (int)b.pct == 40);
    // the plug goes out after a short charge: the cell again, at once, and no trim
    run(&b, 3950, false, 50, 2);
    CHECK(!b.usb && (int)b.pct == 72 && b.trim == 1);
    // a weak USB: the jump tells it
    run(&b, 4350, false, 50, 60);
    CHECK(b.usb && (int)b.pct == 72);
    // a full cell is never the USB
    bat_rail_t f = {.pct = -1, .trim = 1};
    run(&f, 4200, false, 50, 60);
    CHECK(!f.usb && f.pct == 100);
    // a PC with a weak cable: still the USB
    run(&b, 4250, true, 50, 60);
    CHECK(b.usb);
    // a start on the USB: the charge that was saved
    bat_rail_t c = {.pct = -1, .trim = 1};
    run(&c, 4500, false, 35, 2);
    CHECK(c.usb && (int)c.pct == 35);
    // noise between the two values does not change the source
    run(&c, 4360, false, 35, 60);
    CHECK(c.usb);
    // a long time on the charger: full; the plug goes out: the full cell corrects a scale that is 4 % low
    run(&c, 4500, false, 35, 5 * 3600);
    CHECK(c.usb && c.pct == 100);
    run(&c, 3965, false, 35, 2);
    CHECK(!c.usb && c.trim > 1.04f && c.trim < 1.043f && (int)c.mv == BAT_RAIL_FULL_MV && c.pct > 90);
    run(&c, 3552, false, 35, 20);  // (3700 mV)
    CHECK((int)c.pct == 29 || (int)c.pct == 30);
    // a short time on the battery does not lose the full charge
    run(&c, 4500, false, 35, 5 * 3600);
    run(&c, 3965, false, 35, 60);
    run(&c, 4500, false, 35, 240);
    c.trim = 1;
    run(&c, 3965, false, 35, 2);
    CHECK(c.trim > 1.04f);
    // a restart in the charge: the time before it counts
    bat_rail_t r = {.pct = -1, .trim = 1, .charged = BAT_RAIL_FULL_US - 600 * 1000000LL};
    run(&r, 4500, false, 90, 300);
    bat_rail_t q = r;
    run(&q, 3965, false, 90, 2);
    CHECK(q.trim == 1);  // (not full yet)
    run(&r, 4500, false, 90, 400);
    run(&r, 3965, false, 90, 2);
    CHECK(r.trim > 1.04f);
    // a value that is too far away is not an error of the scale (an empty or bad cell)
    run(&c, 4500, false, 35, 6 * 3600);
    const float old = c.trim;
    run(&c, 3300, false, 35, 2);
    CHECK(!c.usb && c.trim == old);
    puts(s_fail ? "bat_rail: FAIL" : "bat_rail: OK");
    return s_fail != 0;
}
