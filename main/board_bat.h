// The charge of a lithium cell from its voltage: the board files with no fuel gauge chip use it (inside the OS). Each
// board file gets its own static copy.
#pragma once
#include <stdint.h>

// Li-ion voltage (mV) to charge (%), a typical curve for a small cell at a low load
static int bat_percent(float mv)
{
    static const int16_t V[] = {3300, 3500, 3600, 3650, 3700, 3750, 3800, 3900, 4000, 4100, 4180};
    static const int8_t P[] = {0, 5, 12, 20, 30, 40, 50, 65, 80, 92, 100};
    if (mv <= V[0]) {
        return 0;
    }
    for (int i = 1; i < (int)(sizeof(V) / sizeof(V[0])); i++) {
        if (mv < V[i]) {
            return P[i - 1] + (int)((mv - V[i - 1]) * (P[i] - P[i - 1]) / (V[i] - V[i - 1]));
        }
    }
    return 100;
}
