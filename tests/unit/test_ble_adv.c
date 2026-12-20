// The unit test of the decision of an advertising set of the background users of the BLE stack (main/ble_adv_core.h,
// used by main/ble_adv.c): the two sets of the iPhone link and of the services of the apps run at the same time; a
// set starts when its part is set or changed and while a connection is free; it stops when its part goes, when the
// last free connection goes, or while the gamepad has the radio; a set that runs with the same part goes on.
// Build and run: python tests/unit/run.py
#include <stdio.h>
#include "ble_adv_core.h"

static int s_fail;
#define CHECK(c)                                                                                                       \
    do {                                                                                                               \
        if (!(c)) {                                                                                                    \
            printf("FAIL line %d: %s\n", __LINE__, #c);                                                                \
            s_fail++;                                                                                                  \
        }                                                                                                              \
    } while (0)

// (ready, other, has, changed, active, full)
static void test_start(void)
{
    CHECK(ble_adv_decide(true, false, true, true, false, false) == ADV_DO_START);   // a new part
    CHECK(ble_adv_decide(true, false, true, false, false, false) == ADV_DO_START);  // the end of the set (a connection)
    CHECK(ble_adv_decide(true, false, true, true, true, false) == ADV_DO_START);    // a change: it starts again
    CHECK(ble_adv_decide(true, false, true, false, true, false) == ADV_DO_NOTHING);  // no change: no stop and start
}

static void test_stop(void)
{
    CHECK(ble_adv_decide(true, false, false, true, true, false) == ADV_DO_STOP);       // the part went
    CHECK(ble_adv_decide(true, false, false, true, false, false) == ADV_DO_NOTHING);   // (and the set was off)
    CHECK(ble_adv_decide(true, false, true, false, true, true) == ADV_DO_STOP);        // the last connection went
    CHECK(ble_adv_decide(true, false, true, true, false, true) == ADV_DO_NOTHING);     // full: it waits for a free one
    CHECK(ble_adv_decide(true, true, true, false, true, false) == ADV_DO_STOP);        // the gamepad has the radio
    CHECK(ble_adv_decide(true, true, true, true, false, false) == ADV_DO_NOTHING);     // (it waits for its end)
    CHECK(ble_adv_decide(false, false, true, true, false, false) == ADV_DO_NOTHING);   // the host is not ready
    CHECK(ble_adv_decide(false, false, true, false, true, false) == ADV_DO_STOP);
}

int main(void)
{
    test_start();
    test_stop();
    if (s_fail) {
        printf("test_ble_adv: %d FAILED\n", s_fail);
        return 1;
    }
    printf("test_ble_adv: OK\n");
    return 0;
}
