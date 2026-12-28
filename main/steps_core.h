// The rules of the step counter of the day (steps.c). Pure C: tests/unit/test_steps.c.
#pragma once

#include <stdint.h>

#define STEPS_RUN    8        // so many steps in a row are a walk: a shake of the hand or a turn in the bed is none
#define STEPS_GAP_US 1500000  // a longer pause ends the row
#define STEPS_BITS   20       // of the saved word: the steps; the bits above: the day (it comes back after 11 years)
#define STEPS_MAX    ((1u << STEPS_BITS) - 1)

typedef struct {
    int64_t last;  // the last step, us
    int run;       // the steps of the row that are not counted yet; STEPS_RUN: it is a walk
} steps_row_t;

// a step of the sensor: the steps to count now (0 until the row is a walk, then all of the row at once)
static inline uint32_t steps_row(steps_row_t *r, int64_t now)
{
    if (now - r->last > STEPS_GAP_US) {
        r->run = 0;
    }
    r->last = now;
    if (r->run == STEPS_RUN) {
        return 1;
    }
    return ++r->run == STEPS_RUN ? STEPS_RUN : 0;
}

// n more steps at the local time (s since 1970): a new day starts at 0
static inline uint32_t steps_add(uint32_t word, int64_t local, uint32_t n)
{
    const uint32_t day = (uint32_t)(local / 86400) << STEPS_BITS;
    const uint32_t old = (word & ~STEPS_MAX) == day ? word & STEPS_MAX : 0;
    return day | (n < STEPS_MAX - old ? old + n : STEPS_MAX);
}
