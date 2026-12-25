// THE BATTERY OF A BOARD THAT MEASURES ITS SUPPLY, NOT ITS CELL (inside the OS; the JC3636F318). On the battery the
// supply is the cell. On USB it is the 5 V of the USB after a diode (about 4.5 to 4.75 V), the charger works alone, and no
// line tells the charge of the cell. So on USB the charge is an estimate: the last charge that the cell showed, plus the
// time on the charger.
// THE TRIM: the ADC of a chip with no calibration values can be wrong by some percent. But a cell that was on the charger
// for some hours has a known voltage, so the first sample after the plug goes out corrects the scale.
// A pure part: the unit test tests/unit/test_bat_rail.c compiles it.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "board_bat.h"

// The USB for sure: a cell gives less, also when it is full (4200 mV) and the scale has no trim yet.
#define BAT_RAIL_USB_MV 4400
// Under this it is the cell for sure. Between the two values a full cell and a weak USB look the same: the source stays
// what it was, and a jump up (the plug, the start) is the USB. So a full cell can count as the USB for a short time, and
// the wrong charge is then near the true one.
#define BAT_RAIL_CELL_MV 4320
#define BAT_RAIL_PLUG_MV 150
// the usual time of a full charge at the current of the charger (0.45 A): 100 % in 2.5 hours
#define BAT_RAIL_US_PER_PCT (90 * 1000000LL)
#define BAT_RAIL_STEP_MV    100                     // a jump of the supply: the plug went in or out (no filter over it)
#define BAT_RAIL_FULL_US    (5 * 3600 * 1000000LL)  // so long on the charger: the cell is full
#define BAT_RAIL_DRAIN      3                       // the time on the battery counts so many times against it
#define BAT_RAIL_FULL_MV    4130                    // a full cell under the load of the board
#define BAT_RAIL_TRIM_MAX   0.08f                   // more than this is not an error of the ADC

typedef struct {
    float mv;         // the supply, filtered (0 = no sample yet)
    float pct;        // the charge of the cell (< 0 = not known yet)
    bool usb;         // the supply is the USB
    float trim;       // the factor of the scale (1 = none; the caller keeps it over a restart)
    int64_t at;       // us: the last sample
    int64_t charged;  // us: the time on the charger, 0 to BAT_RAIL_FULL_US (the caller keeps it over a restart)
} bat_rail_t;

// One sample of the supply: pc = a PC is on the USB for sure; kept = the charge that was saved before the start. True: the
// trim is new.
static inline bool bat_rail_sample(bat_rail_t *b, float raw, bool pc, int kept, int64_t now)
{
    const float mv = raw * b->trim;
    const float d = mv - b->mv;
    const bool was = b->usb;
    bool trimmed = false;
    b->mv = d > BAT_RAIL_STEP_MV || d < -BAT_RAIL_STEP_MV ? mv : b->mv + 0.3f * d;
    b->usb = pc || b->mv >= (b->usb || d > BAT_RAIL_PLUG_MV ? BAT_RAIL_CELL_MV : BAT_RAIL_USB_MV);
    if (!b->usb) {
        const float trim = BAT_RAIL_FULL_MV / raw;
        if (was && b->charged >= BAT_RAIL_FULL_US && trim > 1 - BAT_RAIL_TRIM_MAX && trim < 1 + BAT_RAIL_TRIM_MAX) {
            b->trim = trim;
            b->mv = BAT_RAIL_FULL_MV;
            trimmed = true;
        }
        b->charged -= b->at ? BAT_RAIL_DRAIN * (now - b->at) : 0;
        b->charged = b->charged < 0 ? 0 : b->charged;
        b->pct = (float)bat_percent(b->mv);
    } else {
        b->charged += b->at ? now - b->at : 0;
        b->charged = b->charged > BAT_RAIL_FULL_US ? BAT_RAIL_FULL_US : b->charged;
        if (b->pct < 0) {
            b->pct = (float)kept;
        } else {
            b->pct += (float)(now - b->at) / (float)BAT_RAIL_US_PER_PCT;
        }
        b->pct = b->pct > 100 ? 100 : b->pct;
    }
    b->at = now;
    return trimmed;
}
