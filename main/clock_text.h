#pragma once
// The local time as "HH:MM" (the round menu, the drawer).
#include <stdio.h>
#include <time.h>
#include "tfn/alarm.h"
#include "tz.h"

static inline void clock_text(char *b, size_t n)
{
    char tz[64];
    alarm_tz_get(tz, sizeof tz);
    tz_rule_t z;
    const int64_t utc = (int64_t)time(NULL);
    const int64_t l = utc + (tz_parse(tz, &z) ? tz_offset(&z, utc, NULL) : 0);
    const int m = (int)(((l / 60) % 1440 + 1440) % 1440);
    snprintf(b, n, "%02d:%02d", m / 60, m % 60);
}
