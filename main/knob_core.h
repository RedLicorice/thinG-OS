// THE KNOB WITH A LEVER SWITCH, the pure part (board_f318.c, input.c; tests/unit/test_knob.c).
// The switch has two contacts, one for each way. A step closes the contact of its way for 25 ms or more. When the lever
// springs back, it goes past its middle and touches the OTHER contact for some 0.1 ms, 0.2 ms after the release: that is
// no step to the other side. The contacts bounce too.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define KNOB_REST_US 3000  // the rest of both contacts before a step (the shortest one of a fast spin: 60 ms)

typedef struct {
    bool down;      // a contact is closed
    bool worked;    // a contact was closed before (up_at is good)
    int64_t up_at;  // us: both contacts opened
} knob_t;

// An edge of a contact: low = this contact is closed now, idle = both contacts are open now. True: it is a step.
static inline bool knob_edge(knob_t *k, bool low, bool idle, int64_t now)
{
    bool step = false;
    if (low) {
        step = !k->down && (!k->worked || now - k->up_at >= KNOB_REST_US);
        k->down = k->worked = true;
    } else if (idle && k->down) {
        k->down = false;
        k->up_at = now;
    }
    return step;
}

// THE SPEED of the knob (SETUP > SENSORS > KNOB SPEED): the steps of the menus for the clicks of the knob
#define KNOB_RATES    5
#define KNOB_RATE_DEF 2
static const char *const KNOB_RATE_NAMES[KNOB_RATES] = {"3 CLICKS", "2 CLICKS", "1 CLICK", "X2", "X3"};

// n clicks give the return value in steps; rest keeps the clicks that are not a full step yet (a turn back drops them)
static inline int knob_rate(int rate, int n, int *rest)
{
    static const int8_t MUL[KNOB_RATES] = {1, 1, 1, 2, 3}, DIV[KNOB_RATES] = {3, 2, 1, 1, 1};
    if ((n > 0 && *rest < 0) || (n < 0 && *rest > 0)) {
        *rest = 0;
    }
    const int all = *rest + n, steps = all / DIV[rate];
    *rest = all - steps * DIV[rate];
    return steps * MUL[rate];
}
