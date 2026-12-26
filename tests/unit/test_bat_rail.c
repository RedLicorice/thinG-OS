// The unit test of the battery of a board that measures its supply (main/bat_rail.h): the plug in and out, a low USB, the
// estimate on the charger, the starts, and what the board learns by itself: the full and the empty cell, the speed of the
// charger, no battery.
// Build and run: python tests/unit/run.py
#include "bat_rail.h"
#include <math.h>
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
static const bat_rail_keep_t NEW = {.full = BAT_RAIL_FULL_MV, .empty = BAT_RAIL_EMPTY_MV, .spp = BAT_RAIL_SPP, .pct = 50};

// a sample each 2 s for the time s
static void run(bat_rail_t *b, float mv, bool pc, int secs)
{
    for (int i = 0; i < secs; i += 2) {
        s_t += 2000000;
        bat_rail_sample(b, mv, pc, false, s_t);
    }
}

// a start: the board has only what it kept. lost = there was no power
static bat_rail_t start(bat_rail_keep_t k, float mv, bool lost)
{
    bat_rail_t b = {.k = k};
    s_t += 2000000;
    bat_rail_sample(&b, mv, false, lost, s_t);
    return b;
}

static bat_rail_keep_t with(int pct, int runs)
{
    bat_rail_keep_t k = NEW;
    k.pct = pct;
    k.run = runs;
    return k;
}

static void plug(void)
{
    bat_rail_t b = start(NEW, 3700, true);
    CHECK(!b.usb && (int)b.pct == 30);  // (the saved 50 is too far away)
    // the plug goes in: the charge does not jump to the voltage of the USB, and it goes up slowly
    run(&b, 4620, false, 2);
    CHECK(b.usb && (int)b.pct == 30);
    run(&b, 4580, false, 900);
    CHECK(b.usb && (int)b.pct == 40);
    // the plug goes out: the cell again, and after some seconds its true charge
    run(&b, 3950, false, 2);
    CHECK(!b.usb && (int)b.pct == 40);
    run(&b, 3950, false, 30);
    CHECK((int)b.pct == 72 && b.k.full == BAT_RAIL_FULL_MV && b.k.spp == BAT_RAIL_SPP);
    // a weak USB: the jump tells it
    run(&b, 4350, false, 60);
    CHECK(b.usb && (int)b.pct == 72);
    // a full cell that reads as much as this weak USB: the jump down from a good USB tells it
    run(&b, 4800, false, 60);
    run(&b, 4330, false, 2);
    CHECK(!b.usb);
    // a full cell is never the USB
    bat_rail_t f = start(NEW, 4200, true);
    run(&f, 4200, false, 60);
    CHECK(!f.usb);
    // a PC with a weak cable: still the USB
    run(&f, 4250, true, 60);
    CHECK(f.usb);
    // a start on the USB: the charge that was saved; noise between the two values does not change the source
    bat_rail_t c = start(with(35, 0), 4500, false);
    CHECK(c.usb && (int)c.pct == 35);
    run(&c, 4360, false, 60);
    CHECK(c.usb);
}

// the load pulls the supply down by 100 mV for some seconds: the charge does not follow it
static void load(void)
{
    bat_rail_t b = start(with(40, 0), 3750, false);
    float lo = 100, hi = 0;
    for (int i = 0; i < 60; i++) {
        run(&b, 3640, false, 40);
        run(&b, 3750, false, 20);
        lo = fminf(lo, b.pct);
        hi = fmaxf(hi, b.pct);
    }
    CHECK(lo >= 36 && hi <= 41);
    // a slow fall: the charge follows it, and it never goes up
    run(&b, 3750, false, 1200);
    float last = b.pct;
    for (int mv = 3750; mv > 3500; mv--) {
        run(&b, (float)mv, false, 40);
        CHECK(b.pct <= last);
        last = b.pct;
    }
    CHECK(b.pct < 7);
}

static void full_cell(void)
{
    // a long time on the charger: the full cell corrects a scale that is 4 % low
    bat_rail_t c = start(with(35, 0), 4500, false);
    run(&c, 4500, false, 5 * 3600);
    CHECK(c.usb && c.pct == 100);
    run(&c, 3965, false, 30);
    CHECK(!c.usb && c.k.full == 3965 && c.pct > 90 && (int)bat_rail_mv(&c, 3965) == BAT_RAIL_FULL_MV);
    // a short time on the battery does not lose the full charge
    run(&c, 4500, false, 5 * 3600);
    run(&c, 3965, false, 60);
    run(&c, 4500, false, 240);
    c.k.full = BAT_RAIL_FULL_MV;
    run(&c, 3965, false, 30);
    CHECK(c.k.full == 3965);
    // a restart in the charge: the time before it counts
    bat_rail_keep_t k = with(90, 0);
    k.charged = 290;
    bat_rail_t r = start(k, 4500, false), q = r;
    run(&q, 4500, false, 300);
    run(&q, 3965, false, 30);
    CHECK(q.k.full == BAT_RAIL_FULL_MV);  // (not full yet)
    run(&r, 4500, false, 700);
    run(&r, 3965, false, 30);
    CHECK(r.k.full == 3965);
    // a value that is too far away is not an error of the scale (an empty or bad cell)
    run(&c, 4500, false, 6 * 3600);
    run(&c, 3300, false, 30);
    CHECK(!c.usb && c.k.full == 3965);
    // a scale that is high: no cell has 4250 mV under a load, so no full charge is necessary to see it
    bat_rail_t h = start(with(100, 0), 4250, false);
    run(&h, 4250, false, 60);
    CHECK(fabsf(bat_rail_mv(&h, 4250) - BAT_RAIL_MAX_MV) < 3);
}

static void empty_cell(void)
{
    // the cell goes down to 3480 mV, and the board dies there
    bat_rail_t b = start(with(20, 0), 3650, false);
    run(&b, 3650, false, 60);
    for (int mv = 3650; mv > 3480; mv--) {
        run(&b, (float)mv, false, 20);
    }
    CHECK(b.k.run > 3470 && b.k.run <= 3505);
    // the charger: it starts from 0, and this voltage is nearer to the empty one
    bat_rail_t c = start(b.k, 4600, true);
    CHECK(c.usb && c.pct == 0 && c.k.empty > 3380 && c.k.empty < 3410 && c.k.run != BAT_RUN_NONE);
    // the same start with no power loss (an update): nothing to learn
    c = start(b.k, 4600, false);
    CHECK(c.k.empty == BAT_RAIL_EMPTY_MV && (int)c.pct == b.k.pct);
    // some cycles: the empty end is where the board dies
    bat_rail_keep_t k = b.k;
    for (int i = 0; i < 6; i++) {
        k = start(k, 4600, true).k;
        k.run = 3490;
    }
    CHECK(k.empty > 3480 && k.empty <= 3490);
    bat_rail_t d = start(k, 3490, false);
    CHECK(d.pct < 2);
    // a power loss with a good charge (somebody took the cell out): not an empty cell
    c = start(with(60, 3850), 4600, true);
    CHECK((int)c.pct == 60 && c.k.empty == BAT_RAIL_EMPTY_MV);
}

static void charger(void)
{
    // a charger that is two times slower than the start value: each charge brings the estimate nearer
    bat_rail_t b = start(with(12, 0), 3600, false);
    run(&b, 3600, false, 30);
    for (int i = 0; i < 5; i++) {
        run(&b, 4600, false, 60 * 180);
        run(&b, 3900, false, 30);  // (65 %: +53 % in 3 hours)
        CHECK((int)b.pct == 65);
        run(&b, 3600, false, 3 * 3600);
        CHECK((int)b.pct == 12);
    }
    CHECK(b.k.spp > 190 && b.k.spp < 210);
    // a short charge teaches nothing
    const int old = b.k.spp;
    run(&b, 4600, false, 600);
    run(&b, 3900, false, 30);
    CHECK(b.k.spp == old);
}

static void no_battery(void)
{
    bat_rail_t b = start(NEW, 4600, true);
    CHECK(b.k.run == BAT_RUN_UNKNOWN);
    run(&b, 4600, false, 700);
    CHECK(b.k.run == BAT_RUN_USB);
    // the plug goes out and the board dies at once: there is no battery. An update in between changes nothing
    CHECK(start(b.k, 4600, false).k.run == BAT_RUN_USB);
    bat_rail_t n = start(b.k, 4600, true);
    CHECK(n.k.run == BAT_RUN_NONE);
    run(&n, 4600, false, 3600);
    CHECK(start(n.k, 4600, false).k.run == BAT_RUN_NONE && start(n.k, 4600, true).k.run == BAT_RUN_NONE);
    // a battery again: the board goes on without the USB
    run(&n, 3800, false, 30);
    CHECK(n.k.run == 3800 && (int)n.pct == 50);
}

int main(void)
{
    plug();
    load();
    full_cell();
    empty_cell();
    charger();
    no_battery();
    puts(s_fail ? "bat_rail: FAIL" : "bat_rail: OK");
    return s_fail != 0;
}
