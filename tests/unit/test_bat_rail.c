// The unit test of the battery of a board that measures its supply (main/bat_rail.h): the plug in and out, a low USB, the
// estimate on the charger, a start on the USB.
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
    bat_rail_t b = {.pct = -1};
    run(&b, 3700, false, 50, 2);
    CHECK(!b.usb && (int)b.pct == 30);
    // the plug goes in: the charge does not jump to the voltage of the USB, and it goes up slowly
    run(&b, 4250, false, 50, 2);
    CHECK(b.usb && (int)b.pct == 30);
    run(&b, 4210, false, 50, 900);
    CHECK(b.usb && (int)b.pct == 40);
    // a long time on the charger: full, not more
    run(&b, 4250, false, 50, 4 * 3600);
    CHECK(b.usb && b.pct == 100);
    // the plug goes out: the cell again, at once
    run(&b, 3950, false, 50, 2);
    CHECK(!b.usb && (int)b.pct == 72);
    // a weak USB, under the voltage of a full cell: the jump tells it
    run(&b, 4130, false, 50, 60);
    CHECK(b.usb && (int)b.pct == 72);
    // a full cell after the plug: the cell as soon as it is under the lowest USB
    run(&b, 4130, false, 50, 4 * 3600);
    run(&b, 4070, false, 50, 60);
    CHECK(!b.usb && (int)b.pct == 88);
    // a PC with a weak cable: still the USB
    run(&b, 4100, true, 50, 60);
    CHECK(b.usb);
    // a start on the USB: the charge that was saved
    bat_rail_t c = {.pct = -1};
    run(&c, 4133, false, 35, 2);
    CHECK(c.usb && (int)c.pct == 35);
    // noise between the two values does not change the source
    bat_rail_t d = {.pct = -1};
    run(&d, 4250, false, 35, 20);
    run(&d, 4110, false, 35, 60);
    CHECK(d.usb);
    puts(s_fail ? "bat_rail: FAIL" : "bat_rail: OK");
    return s_fail != 0;
}
