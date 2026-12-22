// The unit test of the clock model (libs/clockcore/clockcore.h): the system zone with and without DST AUTOMATIC, the
// local time of SET TIME to UTC (also in the hours of a change of the summer time), the move of the old watch face key,
// the choices of WATCH FACE, and the stopwatch (start, pause, laps, reset, a restart of the board).
// Build and run: python tests/unit/run.py
#include <stdio.h>
#include <string.h>
#include "clockcore/clockcore.h"
#include "tz.h"

static int s_fail;
#define CHECK(c)                                                                                                       \
    do {                                                                                                               \
        if (!(c)) {                                                                                                    \
            printf("FAIL line %d: %s\n", __LINE__, #c);                                                                \
            s_fail++;                                                                                                  \
        }                                                                                                              \
    } while (0)

// the fakes of the store and of the system zone (tfn/settings.h, tfn/alarm.h)
static uint32_t s_home = 0, s_dst = 0xFFFF;
static char s_zone[64] = "UTC0";
uint32_t store_get(const char *k, uint32_t d)
{
    const uint32_t v = !strcmp(k, "ck_home") ? s_home : !strcmp(k, "tz_dst") ? s_dst : 0xFFFF;
    return v == 0xFFFF || (!strcmp(k, "ck_home") && !v) ? d : v;
}
void store_set(const char *k, uint32_t v)
{
    if (!strcmp(k, "ck_home")) {
        s_home = v;
    } else if (!strcmp(k, "tz_dst")) {
        s_dst = v;
    }
}
void alarm_tz_get(char *o, int m)
{
    snprintf(o, (size_t)m, "%s", s_zone);
}
bool alarm_tz_set(const char *p)
{
    snprintf(s_zone, sizeof s_zone, "%s", p);
    return true;
}

static int city(const char *name)
{
    return ccz_city_of(ccz_hash(name));
}

static void test_zone(void)
{
    char z[64];
    const int berlin = city("BERLIN"), kat = city("KATHMANDU"), teh = city("TEHRAN"), tok = city("TOKYO");
    CHECK(berlin >= 0 && kat >= 0 && teh >= 0 && tok >= 0);
    CHECK(city("NOWHERE") < 0 && ccz_city_or_default(12345) == CITY_HOME_DEFAULT);
    ccz_zone(berlin, true, z, sizeof z);
    CHECK(!strcmp(z, "CET-1CEST,M3.5.0,M10.5.0/3"));
    ccz_zone(berlin, false, z, sizeof z);
    CHECK(!strcmp(z, "CET-1"));
    ccz_zone(kat, false, z, sizeof z);
    CHECK(!strcmp(z, "<+0545>-5:45"));
    ccz_zone(city("ANCHORAGE"), false, z, sizeof z);
    CHECK(!strcmp(z, "AKST9"));
    ccz_zone(city("AUCKLAND"), false, z, sizeof z);
    CHECK(!strcmp(z, "NZST-12"));
    ccz_zone(-1, true, z, sizeof z);  // (no city: the default of the region)
    CHECK(!strcmp(z, CITIES[CITY_HOME_DEFAULT].tz));
    CHECK(ccz_has_dst(CITIES[berlin].tz) && !ccz_has_dst(CITIES[tok].tz) && !ccz_has_dst(CITIES[teh].tz));
    // each standard text parses, has no summer time, and gives the winter offset of its city
    tz_rule_t a, b;
    for (int i = 0; i < NCITY; i++) {
        ccz_zone(i, false, z, sizeof z);
        CHECK(tz_parse(z, &a) && tz_parse(CITIES[i].tz, &b) && !a.has_dst && a.std_east == b.std_east);
    }
    // the summer of 2026 (1 July 12:00 UTC): Berlin +2 with DST AUTOMATIC, +1 without it
    const int64_t jul = tz_days(2026, 7, 1) * 86400 + 12 * 3600;
    ccz_zone(berlin, true, z, sizeof z);
    tz_parse(z, &a);
    CHECK(tz_offset(&a, jul, NULL) == 7200);
    ccz_zone(berlin, false, z, sizeof z);
    tz_parse(z, &a);
    CHECK(tz_offset(&a, jul, NULL) == 3600);
    ccz_utc_text(CITIES[kat].tz, jul, z, sizeof z);
    CHECK(!strcmp(z, "UTC+5:45"));
    ccz_utc_text(CITIES[city("UTC")].tz, jul, z, sizeof z);
    CHECK(!strcmp(z, "UTC"));
    ccz_utc_text(CITIES[city("DENVER")].tz, jul, z, sizeof z);
    CHECK(!strcmp(z, "UTC-6"));
}

// one source of truth: the city and DST AUTOMATIC give the system zone
static void test_apply(void)
{
    CHECK(ccz_home() == CITY_HOME_DEFAULT && ccz_dst());  // (nothing saved)
    ccz_sync();
    CHECK(!strcmp(s_zone, CITIES[CITY_HOME_DEFAULT].tz));
    const int ny = city("NEW YORK");
    ccz_apply(ny, false);
    CHECK(ccz_home() == ny && !ccz_dst() && !strcmp(s_zone, "EST5"));
    snprintf(s_zone, sizeof s_zone, "JST-9");  // (another zone text: the sync puts the home zone back)
    ccz_sync();
    CHECK(!strcmp(s_zone, "EST5"));
    ccz_apply(ny, true);
    CHECK(!strcmp(s_zone, "EST5EDT,M3.2.0,M11.1.0"));
}

static void test_local(void)
{
    tz_rule_t z;
    tz_parse(CITIES[city("BERLIN")].tz, &z);
    // a plain summer time: 14:30 local on 1 July is 12:30 UTC
    const int64_t d = tz_days(2026, 7, 1) * 86400;
    CHECK(ccz_utc_of_local(&z, d + 14 * 3600 + 1800) == d + 12 * 3600 + 1800);
    // 29 March 2026: 02:00 .. 03:00 local does not exist; 02:30 gives a time that shows 03:30
    const int64_t m = tz_days(2026, 3, 29) * 86400;
    const int64_t u = ccz_utc_of_local(&z, m + 2 * 3600 + 1800);
    CHECK(u + tz_offset(&z, u, NULL) == m + 3 * 3600 + 1800 || u + tz_offset(&z, u, NULL) == m + 1 * 3600 + 1800);
    // 25 October 2026: 02:30 local comes twice; the result shows 02:30
    const int64_t o = tz_days(2026, 10, 25) * 86400 + 2 * 3600 + 1800;
    const int64_t v = ccz_utc_of_local(&z, o);
    CHECK(v + tz_offset(&z, v, NULL) == o);
    // no summer time: a fixed offset
    tz_parse("<+0545>-5:45", &z);
    CHECK(ccz_utc_of_local(&z, d) == d - 5 * 3600 - 45 * 60);
}

static void test_face(void)
{
    CHECK(ccf_migrate(0, 0xFF) == (CCF_NEW | CCF_RETRO));                   // (nothing saved)
    CHECK(ccf_migrate(0, 0) == (CCF_NEW | CCF_RETRO | CCF_DIGITAL));        // CLASSIC: the digital view
    CHECK(ccf_migrate(0, 1) == (CCF_NEW | CCF_CHRONO));                     // POCKET WATCH
    CHECK(ccf_migrate(0, 2) == (CCF_NEW | CCF_CHRONO));                     // CHRONO
    CHECK(ccf_migrate(CCF_NEW | CCF_CHRONO, 0) == (CCF_NEW | CCF_CHRONO));  // (moved before: the old key is not read)
    CHECK(ccf_migrate(CCF_NEW | 7, 0xFF) == (CCF_NEW | CCF_RETRO));         // (a face of a newer version)
    uint32_t v = CCF_NEW | CCF_RETRO;
    CHECK(!strcmp(ccf_name(v), "RETRO LCD"));
    v = ccf_next(v);
    CHECK(v == (CCF_NEW | CCF_CHRONO) && !strcmp(ccf_name(v), "CHRONOGRAPH"));
    v = ccf_next(v);
    CHECK((v & CCF_DIGITAL) && !strcmp(ccf_name(v), "DIGITAL"));
    CHECK(ccf_next(v) == (CCF_NEW | CCF_RETRO));
}

static void test_stopwatch(void)
{
    ccs_t s;
    memset(&s, 0, sizeof s);
    CHECK(ccs_ms(&s, 5000) == 0 && !ccs_lap(&s, 5000));
    ccs_toggle(&s, 1000);  // START at 1 s
    CHECK(s.run && ccs_ms(&s, 3500) == 2500);
    CHECK(!ccs_reset(&s));  // (no reset while it runs)
    CHECK(ccs_lap(&s, 2000) && s.nlap == 1 && s.lap[0] == 1000);
    ccs_toggle(&s, 4000);  // PAUSE at 3 s on the stopwatch
    CHECK(!s.run && ccs_ms(&s, 9000) == 3000);
    ccs_toggle(&s, 10000);  // START again: it goes on from 3 s
    CHECK(ccs_ms(&s, 10500) == 3500);
    for (int i = 0; i < CCS_LAPS + 5; i++) {
        ccs_lap(&s, 11000 + (uint32_t)i);
    }
    CHECK(s.nlap == CCS_LAPS && s.lap[CCS_LAPS - 1] == 4000 + CCS_LAPS + 4);
    // a restart of the board: the clock of the board is less than the start of the run
    CHECK(ccs_restore(&s, 500) && !s.run && ccs_ms(&s, 600) == 3000);
    CHECK(!ccs_restore(&s, 700));
    s.nlap = 99;
    CHECK(ccs_restore(&s, 700) && s.nlap == CCS_LAPS);
    CHECK(ccs_reset(&s) && ccs_ms(&s, 800) == 0 && s.nlap == 0);
}

int main(void)
{
    test_zone();
    test_apply();
    test_local();
    test_face();
    test_stopwatch();
    if (s_fail) {
        printf("test_clockcore: %d FAILED\n", s_fail);
        return 1;
    }
    printf("test_clockcore: OK\n");
    return 0;
}
