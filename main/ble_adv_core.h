#pragma once
// The decision of one advertising set of ble_adv.c, a pure function (the host test: tests/unit/test_ble_adv.c).
#include <stdbool.h>

typedef enum {
    ADV_DO_NOTHING,
    ADV_DO_STOP,
    ADV_DO_START,  // (a set that advertises stops first: its part changed)
} adv_do_t;

// ready: the host is ready; other: another advertiser has the radio (the gamepad); has: the part is set; changed: the
// part changed since the last start; active: the set advertises now; full: all the connections are in use (a central
// that connects now finds no room)
static inline adv_do_t ble_adv_decide(bool ready, bool other, bool has, bool changed, bool active, bool full)
{
    if (!ready || other || !has || full) {
        return active ? ADV_DO_STOP : ADV_DO_NOTHING;
    }
    return active && !changed ? ADV_DO_NOTHING : ADV_DO_START;
}
