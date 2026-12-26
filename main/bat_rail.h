// THE BATTERY OF A BOARD THAT MEASURES ITS SUPPLY, NOT ITS CELL (inside the OS; the JC3636F318). On the battery the
// supply is the cell. On USB it is the 5 V of the USB after a diode (about 4.5 to 4.9 V), the charger works alone, and no
// line tells the charge of the cell. So on USB the charge is an estimate: the last charge that the cell showed, plus the
// time on the charger.
// IT CALIBRATES ITSELF: the ADC of a chip with no calibration values can be wrong by some percent, and nobody has to
// help. It learns four things from the normal use, and the caller keeps them over a restart (bat_rail_keep_t):
//   full   what the ADC reads for a full cell: after some hours on the charger, or when it reads more than a cell can have
//   empty  what it read last before the board died: a power loss on the battery tells it at the next start
//   spp    the seconds of the charger for one percent: from the charge before the plug went in and after it went out
//   run    a power loss after a time on USB: there is no battery (with one, the board goes on without the USB)
// THE LOAD: the supply sinks by 100 mV and more when the board works. The highest values are the nearest to the cell at
// rest, so the charge follows them: up at once, down only as fast as a cell can go down.
// A pure part: the unit test tests/unit/test_bat_rail.c compiles it.
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "board_bat.h"

// The USB for sure: a cell gives less, also when it is full (4200 mV) and the scale is not right yet.
#define BAT_RAIL_USB_MV 4400
// Under this it is the cell for sure. Between the two values a full cell and a weak USB look the same: the source stays
// what it was, a jump up (the plug, the start) is the USB, and a big jump down is the cell.
#define BAT_RAIL_CELL_MV   4320
#define BAT_RAIL_PLUG_MV   150
#define BAT_RAIL_UNPLUG_MV 250
#define BAT_RAIL_STEP_MV   100                     // a jump of the supply: the plug went in or out (no filter over it)
#define BAT_RAIL_SETTLE_US (20 * 1000000LL)        // so long on the cell: its highest value is a good one
#define BAT_RAIL_FALL      0.3f                    // mV per second: the fastest fall of a cell under the full load
#define BAT_RAIL_GAP_US    (60 * 1000000LL)        // one sample after a longer time counts as this time
#define BAT_RAIL_DOWN_US   (20 * 1000000LL)        // the charge on the battery: 1 % less takes at least this time,
#define BAT_RAIL_UP_US     (300 * 1000000LL)       // and 1 % more (only a correction) this time
#define BAT_RAIL_FULL_US   (5 * 3600 * 1000000LL)  // so long on the charger: the cell is full
#define BAT_RAIL_DRAIN     3                       // the time on the battery counts so many times against it
#define BAT_RAIL_FULL_MV   4130                    // a full cell under the load of the board
#define BAT_RAIL_MAX_MV    4180                    // no cell shows more under a load: the scale is wrong
#define BAT_RAIL_EMPTY_MV  3300                    // the 0 % of bat_percent()
#define BAT_RAIL_FLAT_MV   3700                    // a power loss under this: the cell was empty
#define BAT_RAIL_EMPTY_MAX 3600                    // (the board can not die higher than this from an empty cell)
#define BAT_RAIL_TRIM_MAX  0.08f                   // more than this is not an error of the ADC
#define BAT_RAIL_SPP       90                      // the start value: 0.45 A, 100 % in 2.5 hours
#define BAT_RAIL_SPP_MIN   40
#define BAT_RAIL_SPP_MAX   300
#define BAT_RAIL_LEARN_US  (20 * 60 * 1000000LL)  // a shorter charge teaches nothing about the charger
#define BAT_RAIL_NEAR      15                     // a start on the battery: the saved charge is good within this

// `run`: how the board got its power (more than these: the last voltage of the cell, not corrected)
#define BAT_RUN_UNKNOWN 0
#define BAT_RUN_USB     1                      // the USB for a time
#define BAT_RUN_NONE    2                      // the USB, and there is no battery
#define BAT_RAIL_RUN_US (10 * 60 * 1000000LL)  // the time for BAT_RUN_USB (a flat cell can go on after this)

typedef struct {
    int full;     // mV of the ADC with a full cell (BAT_RAIL_FULL_MV = the scale is right)
    int empty;    // mV of the ADC when the cell is empty
    int spp;      // seconds on the charger for 1 %
    int run;      // BAT_RUN_* or mV of the ADC
    int pct;      // the charge
    int charged;  // minutes on the charger, up to a full cell
} bat_rail_keep_t;

typedef struct {
    bat_rail_keep_t k;  // the caller loads it before the first sample, and saves it when it changes
    float raw;          // the supply as the ADC gives it, filtered (0 = no sample yet)
    float top;          // the cell with no load, near enough: the highest of raw
    float pct;          // the charge of the cell
    bool usb;           // the supply is the USB
    bool settle;        // the first seconds on the cell
    bool full;          // the cell was full when the plug went out
    float in;           // the charge when the plug went in
    int64_t at;         // us: the last sample
    int64_t from;       // us: the start of this source
    int64_t charge_us;  // us: how long the plug was in
    int64_t charged;    // us: the time on the charger, 0 to BAT_RAIL_FULL_US
} bat_rail_t;

// the corrected voltage
static inline float bat_rail_mv(const bat_rail_t *b, float raw)
{
    return raw * BAT_RAIL_FULL_MV / (float)b->k.full;
}

// the charge that the cell shows: the curve between the two ends that the board learned
static inline float bat_rail_curve(const bat_rail_t *b)
{
    return (float)bat_percent(BAT_RAIL_EMPTY_MV + (b->top - (float)b->k.empty) *
                                                          (BAT_RAIL_FULL_MV - BAT_RAIL_EMPTY_MV) /
                                                          (float)(b->k.full - b->k.empty));
}

static inline void bat_rail_set_full(bat_rail_t *b, float full)
{
    if (full > BAT_RAIL_FULL_MV * (1 - BAT_RAIL_TRIM_MAX) && full < BAT_RAIL_FULL_MV * (1 + BAT_RAIL_TRIM_MAX)) {
        b->k.full = (int)(full + 0.5f);
    }
}

// The first sample. lost = the board had no power before this start.
static inline void bat_rail_start(bat_rail_t *b, bool lost)
{
    const int run = b->k.run;
    b->pct = (float)b->k.pct;
    b->charged = b->k.charged * 60000000LL;
    if (!b->usb) {
        const float d = bat_rail_curve(b) - b->pct;
        b->pct += d > BAT_RAIL_NEAR || d < -BAT_RAIL_NEAR ? d : 0;
    } else if (lost && run == BAT_RUN_USB) {
        b->k.run = BAT_RUN_NONE;
    } else if (lost && run > BAT_RUN_NONE && bat_rail_mv(b, (float)run) < BAT_RAIL_FLAT_MV) {
        const int max = BAT_RAIL_EMPTY_MAX * b->k.full / BAT_RAIL_FULL_MV;
        b->k.empty = (b->k.empty + (run < max ? run : max)) / 2;  // (half: one bad contact does not spoil it)
        b->k.run = BAT_RUN_UNKNOWN;
        b->pct = 0;
        b->charged = 0;
    }
    b->in = b->pct;
}

// The plug is out for some seconds: the cell shows its charge, and what the board can learn from it.
static inline void bat_rail_settled(bat_rail_t *b)
{
    if (b->full) {
        bat_rail_set_full(b, b->top);
    }
    const float now = bat_rail_curve(b), gain = now - b->in;
    if (!b->full && b->charge_us >= BAT_RAIL_LEARN_US && gain >= 15 && now <= 90) {
        const int spp = (b->k.spp + (int)((float)(b->charge_us / 1000000) / gain)) / 2;
        b->k.spp = spp < BAT_RAIL_SPP_MIN ? BAT_RAIL_SPP_MIN : spp > BAT_RAIL_SPP_MAX ? BAT_RAIL_SPP_MAX : spp;
    }
    b->pct = now;
}

// The time dt (us) on the cell.
static inline void bat_rail_cell(bat_rail_t *b, int64_t dt)
{
    const float s = (float)(dt > BAT_RAIL_GAP_US ? BAT_RAIL_GAP_US : dt) / 1e6f;
    const float low = b->top - BAT_RAIL_FALL * s;
    b->top = b->raw > low ? b->raw : low;
    b->charged -= BAT_RAIL_DRAIN * dt;
    b->charged = b->charged < 0 ? 0 : b->charged;
    if (b->at - b->from < BAT_RAIL_SETTLE_US) {
        return;
    }
    if (bat_rail_mv(b, b->top) > BAT_RAIL_MAX_MV) {
        bat_rail_set_full(b, b->top * BAT_RAIL_FULL_MV / BAT_RAIL_MAX_MV);
    }
    if (b->settle) {
        b->settle = false;
        bat_rail_settled(b);
    } else {
        const float to = bat_rail_curve(b), down = (float)dt / BAT_RAIL_DOWN_US, up = (float)dt / BAT_RAIL_UP_US;
        b->pct = to < b->pct - down ? b->pct - down : to > b->pct + up ? b->pct + up : to;
    }
    // (big steps, and small ones near the end: the flash sees few writes)
    const float left = b->top - (float)b->k.run, step = bat_rail_mv(b, b->top) < BAT_RAIL_FLAT_MV ? 20 : 100;
    if (b->k.run <= BAT_RUN_NONE || left < -step || left > 100) {
        b->k.run = (int)b->top;
    }
}

// One sample of the supply. pc = a PC is on the USB for sure; lost: see bat_rail_start().
static inline void bat_rail_sample(bat_rail_t *b, float raw, bool pc, bool lost, int64_t now)
{
    const bool first = !b->at, was = b->usb;
    const int64_t dt = first ? 0 : now - b->at;
    const float d = bat_rail_mv(b, raw - b->raw);
    b->raw = d > BAT_RAIL_STEP_MV || d < -BAT_RAIL_STEP_MV ? raw : b->raw + 0.3f * (raw - b->raw);
    const float mv = bat_rail_mv(b, b->raw);
    const bool out = d < -BAT_RAIL_UNPLUG_MV && mv < BAT_RAIL_USB_MV;
    b->usb = pc || (!out && mv >= (was || d > BAT_RAIL_PLUG_MV ? BAT_RAIL_CELL_MV : BAT_RAIL_USB_MV));
    b->at = now;
    if (first) {
        b->top = b->raw;
        b->from = now;
        bat_rail_start(b, lost);
    } else if (b->usb != was) {
        if (b->usb) {
            b->in = b->pct;
        } else {
            b->top = b->raw;
            b->charge_us = now - b->from;
            b->full = b->charged >= BAT_RAIL_FULL_US;
        }
        b->settle = !b->usb;
        b->from = now;
    }
    if (b->usb) {
        b->charged += dt;
        b->charged = b->charged > BAT_RAIL_FULL_US ? BAT_RAIL_FULL_US : b->charged;
        b->pct += (float)dt / 1e6f / (float)b->k.spp;
        b->pct = b->pct > 100 ? 100 : b->pct;
        if (b->k.run != BAT_RUN_NONE && now - b->from >= BAT_RAIL_RUN_US) {
            b->k.run = BAT_RUN_USB;
        }
    } else {
        bat_rail_cell(b, dt);
    }
    b->k.pct = (int)b->pct;
    b->k.charged = (int)(b->charged / 60000000);
}
