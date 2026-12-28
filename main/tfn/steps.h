#pragma once

#include <stdbool.h>
#include <stdint.h>

// The steps of the day. The board counts them all the time, in each app and with the screen off, and keeps them over a
// restart; the count starts again at midnight. A row of a few steps is no walk and does not count.
uint32_t steps_today(void);
// The counter is on (an app such as FITNESS has the switch). A board with no motion sensor: always false.
bool steps_on(void);
void steps_set_on(bool on);
