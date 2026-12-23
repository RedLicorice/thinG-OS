// THE BATTERY OF A BOARD THAT MEASURES ITS SUPPLY, NOT ITS CELL (inside the OS; the JC3636F318). On the battery the
// supply is the cell. On USB it is the 5 V of the USB after a diode (4.13 to 4.25 V with a PC), the charger works alone, and no line
// tells the charge of the cell. So on USB the charge is an estimate: the last charge that the cell showed, plus the time
// on the charger. A pure part: the unit test tests/unit/test_bat_rail.c compiles it.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "board_bat.h"

// The USB for sure: a cell gives less under the load of the board, also when it is full.
#define BAT_RAIL_USB_MV 4190
// Under this it is the cell for sure. Between the two values a full cell and a weak USB look the same: the source stays
// what it was, and a jump up (the plug, the start) is the USB. So a full cell can count as the USB for a short time, and
// the wrong charge is then near the true one.
#define BAT_RAIL_CELL_MV 4090
#define BAT_RAIL_PLUG_MV 150
// the usual time of a full charge at the current of the charger (0.45 A): 100 % in 2.5 hours
#define BAT_RAIL_US_PER_PCT (90 * 1000000LL)
#define BAT_RAIL_STEP_MV    100  // a jump of the supply: the plug went in or out (no filter over it)

typedef struct {
    float mv;    // the supply, filtered (0 = no sample yet)
    float pct;   // the charge of the cell (< 0 = not known yet)
    bool usb;    // the supply is the USB
    int64_t at;  // us: the last sample
} bat_rail_t;

// one sample of the supply: pc = a PC is on the USB for sure; kept = the charge that was saved before the start
static inline void bat_rail_sample(bat_rail_t *b, float mv, bool pc, int kept, int64_t now)
{
    const float d = mv - b->mv;
    b->mv = d > BAT_RAIL_STEP_MV || d < -BAT_RAIL_STEP_MV ? mv : b->mv + 0.3f * d;
    b->usb = pc || b->mv >= (b->usb || d > BAT_RAIL_PLUG_MV ? BAT_RAIL_CELL_MV : BAT_RAIL_USB_MV);
    if (!b->usb) {
        b->pct = (float)bat_percent(b->mv);
    } else {
        if (b->pct < 0) {
            b->pct = (float)kept;
        } else {
            b->pct += (float)(now - b->at) / (float)BAT_RAIL_US_PER_PCT;
        }
        b->pct = b->pct > 100 ? 100 : b->pct;
    }
    b->at = now;
}
