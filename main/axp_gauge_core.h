#pragma once
// The battery percent of the AXP2101 with a CHARGE LIMIT, the pure part (pmic_axp2101.c). No ESP-IDF call
// (tests/unit/test_axp_gauge.c).
//
// The gauge of the chip (0xA4) has a true scale (4.02 V: 86 %), but the end of a charge sets it to 100, also with a
// target of 4.0 V, and it counts down from there on the battery. So: no more than the limit is shown, and after such a
// charge the gauge makes a new estimate from the voltage (measured on an AMOLED-1.75C: 100 -> 86).
#include <stdbool.h>

typedef struct {
    int limit;   // the charge limit in % (100: none)
    int pct;     // the percent to show, -1 = no battery or no read yet
    bool asked;  // a new estimate was asked for, and the gauge did not leave 100 since then: no second one
} axp_gauge_t;

// One read of the chip: the gauge raw, the battery voltage mv, present: a battery is there, done: the charger ended the
// charge. True: reset the gauge now (a new estimate; it takes about 1 s, with 0 % and 0 mV in the registers).
static inline bool axp_gauge_step(axp_gauge_t *g, int raw, int mv, bool present, bool done)
{
    if (!present) {
        g->pct = -1;
        return false;
    }
    if (mv == 0) {
        return false;  // (the estimate runs: the last percent stays)
    }
    if (done || raw < 100) {
        g->asked = false;
    } else if (g->limit < 100 && !g->asked) {
        g->asked = true;
        g->pct = g->limit;
        return true;
    }
    g->pct = raw < g->limit ? raw : g->limit;
    return false;
}
