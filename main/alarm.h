#pragma once
// The OS part of this header: the public part (the API of the apps) is in tfn/alarm.h.
#include "tfn/alarm.h"

#include <stdbool.h>
#include <stdint.h>

#define ALARM_SOUNDS 4

void alarm_init(void);      // main.c: load, read the clock chip, start the task
int64_t clock_local(void);  // the local time now: seconds since 1970 in the home zone (only with clock_time_ok())
void clock_log(void);       // the console "clock": the source, the time, the time of the chip
// Set the time (UTC seconds) from a source with no network, as the time of an iPhone (ios_link.c) or SETUP > CLOCK > SET
// TIME: the system clock and the clock chip; clock_source() says 1 then (not the network, which replaces it when the
// board is online).
void clock_set_time(int64_t utc);
// SPEAK AT AN ALARM (SETUP > NOTIFICATIONS, store key sp_alarm, default off): a board with the voice (the app VOICE)
// says the time, the label and the weather at an alarm, and the length of a timer at its end
bool alarm_voice_on(void);
void alarm_voice_set(bool on);
