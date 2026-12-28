// The unit test of the step counter of the day (main/steps_core.h): a row shorter than STEPS_RUN does not count, a walk
// counts from its first step, a pause ends the row; a new day starts at 0, the day comes back from the saved word.
// Build and run: python tests/unit/run.py
#include <stdio.h>
#include "steps_core.h"

static int s_fail;
#define CHECK(c)                                                                                                       \
    do {                                                                                                               \
        if (!(c)) {                                                                                                    \
            printf("FAIL line %d: %s\n", __LINE__, #c);                                                                \
            s_fail++;                                                                                                  \
        }                                                                                                              \
    } while (0)

static steps_row_t s_row;
static int64_t s_t = 5000000;

static uint32_t walk(int steps, int64_t each_us)
{
    uint32_t n = 0;
    for (int i = 0; i < steps; i++) {
        n += steps_row(&s_row, s_t += each_us);
    }
    return n;
}

int main(void)
{
    CHECK(walk(STEPS_RUN - 1, 500000) == 0);
    s_t += 60000000;
    CHECK(walk(100, 550000) == 100);
    CHECK(walk(5, 550000) == 5);
    s_t += 3000000;
    CHECK(walk(3, 400000) == 0);
    CHECK(walk(20, STEPS_GAP_US + 1) == 0);

    const int64_t noon = 20815LL * 86400 + 43200;
    uint32_t w = steps_add(0, noon, 8);
    CHECK((w & STEPS_MAX) == 8);
    w = steps_add(w, noon + 43199, 100);
    CHECK((w & STEPS_MAX) == 108);
    CHECK((steps_add(w, noon + 43199, 0) & STEPS_MAX) == 108);
    CHECK((steps_add(w, noon + 43200, 0) & STEPS_MAX) == 0);
    CHECK((steps_add(w, noon + 43200, 5) & STEPS_MAX) == 5);
    CHECK((steps_add(w, noon, 0xffffffff) & STEPS_MAX) == STEPS_MAX);
    CHECK((steps_add(w, noon, 0xffffffff) & ~STEPS_MAX) == (w & ~STEPS_MAX));

    printf(s_fail ? "%d faults\n" : "steps: OK\n", s_fail);
    return s_fail != 0;
}
