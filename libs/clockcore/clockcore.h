#pragma once
// clockcore: the shared model of the clock of the board, for SETUP > CLOCK (main/app_settings_clock.c) and the CLOCK
// app (apps/clock). One header with static functions: each source file that includes it has its own copy (no ABI
// names, no new firmware). Plain C (no ESP-IDF): the unit test tests/unit/test_clockcore.c compiles it.
//
// - THE HOME ZONE: one source of truth. The city of the board (store key "ck_home": the hash of its English name)
//   and DST AUTOMATIC (store key "tz_dst", 1 = on, the default) give the POSIX TZ text of the system zone
//   (alarm_tz_set of tfn/alarm.h): the rule of the city, or with DST AUTOMATIC off only its standard time (the text
//   up to the end of the standard offset: "CET-1CEST,M3.5.0,M10.5.0/3" gives "CET-1"). SETUP and CLOCK both write
//   the zone through ccz_zone(); a change in one shows in the other.
// - THE WATCH FACES of a round panel (store key "ck_face"): RETRO LCD or CHRONOGRAPH, and the DIGITAL view of a long
//   press (bit CCF_DIGITAL). The old key "clock_face" (0 CLASSIC, 1 POCKET WATCH, 2 CHRONO) moves to it once.
// - THE STOPWATCH: its state (running or paused, the start, the time of the runs that ended, the laps) as pure
//   functions of the time now (ms of the clock of the board).
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "tfn/alarm.h"
#include "tfn/settings.h"
#include "tfn/tz.h"
#include "clockcore/cities.inc"

// ================================================================ the home zone

// the hash of a city name (FNV-1a; never 0): the value of "ck_home" (CLOCK, STANDBY and HEBREW CALENDAR use it)
static inline uint32_t ccz_hash(const char *s)
{
    uint32_t h = 2166136261u;
    for (; *s; s++) {
        h = (h ^ (uint8_t)*s) * 16777619u;
    }
    return h ? h : 1;
}
// the city of a hash, -1 = none
static inline int ccz_city_of(uint32_t h)
{
    for (int i = 0; i < NCITY; i++) {
        if (ccz_hash(CITIES[i].name[0]) == h) {
            return i;
        }
    }
    return -1;
}
// the city of a hash, or the default city of the region
static inline int ccz_city_or_default(uint32_t h)
{
    const int c = ccz_city_of(h);
    return c >= 0 ? c : CITY_HOME_DEFAULT;
}

// the length of the standard part of a POSIX TZ text: the name ("CET" or "<+0330>") and the offset ("-1", "-5:45"),
// with no summer time after it
static inline int ccz_std_len(const char *p)
{
    int i = 0;
    if (p[0] == '<') {
        while (p[i] && p[i] != '>') {
            i++;
        }
        i += p[i] == '>';
    } else {
        while ((p[i] >= 'A' && p[i] <= 'Z') || (p[i] >= 'a' && p[i] <= 'z')) {
            i++;
        }
    }
    i += p[i] == '+' || p[i] == '-';
    while ((p[i] >= '0' && p[i] <= '9') || p[i] == ':') {
        i++;
    }
    return i;
}
// true when the zone text has a summer time
static inline bool ccz_has_dst(const char *p)
{
    return p[ccz_std_len(p)] != 0;
}
// the POSIX TZ text of the system zone: the rule of city c, or only its standard time when dst is false
static inline void ccz_zone(int c, bool dst, char *out, int max)
{
    const char *p = CITIES[c < 0 || c >= NCITY ? CITY_HOME_DEFAULT : c].tz;
    snprintf(out, (size_t)max, "%.*s", dst ? (int)strlen(p) : ccz_std_len(p), p);
}
// the UTC time (s) of a local time of the zone z (SET TIME: the hand of the user is the local time). In the hour that
// the summer time skips, the time after the change; in the hour that comes twice, the first one.
static inline int64_t ccz_utc_of_local(const tz_rule_t *z, int64_t local)
{
    const int64_t u0 = local - tz_offset(z, local, NULL);
    const int64_t u1 = local - tz_offset(z, u0, NULL);
    return u1 + tz_offset(z, u1, NULL) == local ? u1 : u0;
}
// the home city and DST AUTOMATIC as they are saved
static inline int ccz_home(void)
{
    return ccz_city_or_default(store_get("ck_home", 0));
}
static inline bool ccz_dst(void)
{
    return store_get("tz_dst", 1) != 0;
}
// a new home city or DST AUTOMATIC: saved, and the system zone follows (alarm_tz_set)
static inline void ccz_apply(int c, bool dst)
{
    char z[64];
    ccz_zone(c, dst, z, sizeof z);
    store_set("ck_home", ccz_hash(CITIES[c < 0 || c >= NCITY ? CITY_HOME_DEFAULT : c].name[0]));
    store_set("tz_dst", dst ? 1 : 0);
    alarm_tz_set(z);
}
// the system zone as the saved city and DST AUTOMATIC say, when it is not the same (CLOCK at its start: another zone
// text, of an older firmware or of another page, gives way to the home city)
static inline void ccz_sync(void)
{
    char z[64], now[64];
    ccz_zone(ccz_home(), ccz_dst(), z, sizeof z);
    alarm_tz_get(now, sizeof now);
    if (strcmp(now, z)) {
        alarm_tz_set(z);
    }
}
// "UTC+2", "UTC-3:30" (the offset now of the zone text p at the time utc)
static inline void ccz_utc_text(const char *p, int64_t utc, char *out, int max)
{
    tz_rule_t z;
    const int o = tz_parse(p, &z) ? tz_offset(&z, utc, NULL) : 0;
    const int a = o < 0 ? -o : o;
    if (a % 3600) {
        snprintf(out, (size_t)max, "UTC%c%d:%02d", o < 0 ? '-' : '+', a / 3600, a % 3600 / 60);
    } else if (a) {
        snprintf(out, (size_t)max, "UTC%c%d", o < 0 ? '-' : '+', a / 3600);
    } else {
        snprintf(out, (size_t)max, "UTC");
    }
}

// ================================================================ the watch faces
enum {
    CCF_RETRO,       // RETRO LCD: an 80s digital watch
    CCF_CHRONO,      // CHRONOGRAPH: an analog chronograph (its hands follow the stopwatch)
    CCF_N,           // (the faces)
    CCF_DIGITAL = 8  // the bit of the DIGITAL view (a long press on the face)
};
#define CCF_NEW 0x80  // the bit of a value of "ck_face" (no value: the old key "clock_face" moves)
// the value of "ck_face" from the saved values: cur = "ck_face" (0 = none), old = "clock_face" (0xFF = none). The old
// faces: CLASSIC (the page with the big digits) goes to the DIGITAL view, POCKET WATCH and CHRONO to CHRONOGRAPH (an
// analog face); no old face gives RETRO LCD.
static inline uint32_t ccf_migrate(uint32_t cur, uint32_t old)
{
    if (cur & CCF_NEW) {
        const uint32_t f = cur & 7;
        return CCF_NEW | (f < CCF_N ? f : CCF_RETRO) | (cur & CCF_DIGITAL);
    }
    switch (old) {
    case 0:
        return CCF_NEW | CCF_RETRO | CCF_DIGITAL;
    case 1:
    case 2:
        return CCF_NEW | CCF_CHRONO;
    default:
        return CCF_NEW | CCF_RETRO;
    }
}
// the next choice of SETUP > CLOCK > WATCH FACE: RETRO LCD, CHRONOGRAPH, DIGITAL, then RETRO LCD again
static inline uint32_t ccf_next(uint32_t v)
{
    if (v & CCF_DIGITAL) {
        return CCF_NEW | CCF_RETRO;
    }
    return (v & 7) + 1 < CCF_N ? CCF_NEW | ((v & 7) + 1) : CCF_NEW | (v & 7) | CCF_DIGITAL;
}
// the name of a choice
static inline const char *ccf_name(uint32_t v)
{
    return v & CCF_DIGITAL ? "DIGITAL" : (v & 7) == CCF_CHRONO ? "CHRONOGRAPH" : "RETRO LCD";
}

// ================================================================ the stopwatch
#define CCS_LAPS 20
typedef struct {
    bool run;
    uint32_t t0, acc;        // the start of this run (ms of the board clock); the time of the runs that ended
    uint32_t lap[CCS_LAPS];  // the time at each lap (ms since the start)
    int nlap;
} ccs_t;
// the time on the stopwatch now (ms)
static inline uint32_t ccs_ms(const ccs_t *s, uint32_t now)
{
    return s->acc + (s->run ? now - s->t0 : 0);
}
// START / PAUSE
static inline void ccs_toggle(ccs_t *s, uint32_t now)
{
    if (s->run) {
        s->acc = ccs_ms(s, now);
        s->run = false;
    } else {
        s->t0 = now;
        s->run = true;
    }
}
// a lap (only while it runs; the oldest lap goes when the list is full); false = no lap
static inline bool ccs_lap(ccs_t *s, uint32_t now)
{
    if (!s->run) {
        return false;
    }
    if (s->nlap == CCS_LAPS) {
        memmove(s->lap, s->lap + 1, sizeof(s->lap[0]) * (CCS_LAPS - 1));
        s->nlap--;
    }
    s->lap[s->nlap++] = ccs_ms(s, now);
    return true;
}
// RESET (only while it is paused); false = no reset
static inline bool ccs_reset(ccs_t *s)
{
    if (s->run) {
        return false;
    }
    s->acc = 0;
    s->nlap = 0;
    return true;
}
// a state that was saved before: the laps in their range; a run that started after now (the board started again:
// the clock of the board began at 0) is lost, and the stopwatch stops at the time before it; true = it changed
static inline bool ccs_restore(ccs_t *s, uint32_t now)
{
    bool ch = false;
    if (s->nlap < 0 || s->nlap > CCS_LAPS) {
        s->nlap = s->nlap < 0 ? 0 : CCS_LAPS;
        ch = true;
    }
    if (s->run && s->t0 > now) {
        s->run = false;
        ch = true;
    }
    return ch;
}
