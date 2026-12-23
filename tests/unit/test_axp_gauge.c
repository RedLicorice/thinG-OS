// The unit test of the battery percent of the AXP2101 with a CHARGE LIMIT (main/axp_gauge_core.h).
// Build and run: python tests/unit/run.py
#include "axp_gauge_core.h"
#include <stdio.h>

static int s_fail;
#define CHECK(c)                                                                                                       \
    do {                                                                                                               \
        if (!(c)) {                                                                                                    \
            printf("FAIL line %d: %s\n", __LINE__, #c);                                                                \
            s_fail++;                                                                                                  \
        }                                                                                                              \
    } while (0)

int main(void)
{
    // a charge to the limit of 80 %, then the battery
    axp_gauge_t g = {.limit = 80, .pct = -1};
    CHECK(!axp_gauge_step(&g, 55, 3900, true, false) && g.pct == 55);
    CHECK(!axp_gauge_step(&g, 84, 4000, true, false) && g.pct == 80);
    CHECK(!axp_gauge_step(&g, 100, 4024, true, true) && g.pct == 80);  // the end of the charge: the chip says 100
    CHECK(!axp_gauge_step(&g, 100, 4024, true, true) && g.pct == 80);  // (no reset while the charger holds it at 100)
    CHECK(axp_gauge_step(&g, 100, 4020, true, false) && g.pct == 80);  // off the charger: a new estimate
    CHECK(!axp_gauge_step(&g, 0, 0, true, false) && g.pct == 80);      // it runs: no 0 % on the screen
    CHECK(!axp_gauge_step(&g, 86, 4020, true, false) && g.pct == 80);
    CHECK(!axp_gauge_step(&g, 79, 3990, true, false) && g.pct == 79);
    // the next charge asks again
    CHECK(!axp_gauge_step(&g, 100, 4024, true, true) && g.pct == 80);
    CHECK(axp_gauge_step(&g, 100, 4020, true, false));
    // a full battery (the limit was 100 before): one estimate only
    CHECK(!axp_gauge_step(&g, 100, 4190, true, false) && g.pct == 80);
    CHECK(!axp_gauge_step(&g, 100, 4190, true, false) && g.pct == 80);
    // the start on the battery with the 100 of the last charge
    g = (axp_gauge_t){.limit = 90, .pct = -1};
    CHECK(axp_gauge_step(&g, 100, 4080, true, false) && g.pct == 90);
    // no limit: the gauge as it is
    g = (axp_gauge_t){.limit = 100, .pct = -1};
    CHECK(!axp_gauge_step(&g, 100, 4190, true, false) && g.pct == 100);
    CHECK(!axp_gauge_step(&g, 97, 4150, true, false) && g.pct == 97);
    CHECK(!axp_gauge_step(&g, 0, 3300, true, false) && g.pct == 0);
    // no battery
    CHECK(!axp_gauge_step(&g, 100, 0, false, false) && g.pct == -1);
    printf("test_axp_gauge: %s\n", s_fail ? "FAIL" : "ok");
    return s_fail != 0;
}
