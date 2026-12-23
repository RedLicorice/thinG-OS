#pragma once
// THE UPDATER, the pure part (updater.c): the list file of the update server, the order of two versions, the text of a
// version and the time of the night install. Static functions with no ESP-IDF call (tests/unit/test_updater.c).
//
// The list file <address>/<kind>.txt, one "name=value" on a line:
//   ver=DEV-261223035829-27ea52fc     the version in the image
//   file=am175-DEV-261223035829-27ea52fc.bin   the signed image, next to the list file
//   size=3028528                      its bytes (the image and the trailer TFNOTA1)
//   notes=What is new                 one line (optional)
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "tz.h"

#define UPD_VER   33
#define UPD_FILE  80
#define UPD_NOTES 160
#define UPD_URL   192  // one address, or two with a ',' between them (the second one when the first gives no answer)

typedef struct {
    char ver[UPD_VER];
    char file[UPD_FILE];
    char notes[UPD_NOTES];
    int size;
} upd_info_t;

// the value of the line "name=" of the text t into out (cut at n - 1); false = no such line or an empty value
static inline bool upd__value(const char *t, const char *name, char *out, size_t n)
{
    const size_t nl = strlen(name);
    out[0] = 0;
    for (const char *p = t; p && *p; p = strchr(p, '\n') ? strchr(p, '\n') + 1 : NULL) {
        if (!strncmp(p, name, nl) && p[nl] == '=') {
            const char *v = p + nl + 1;
            const size_t len = strcspn(v, "\r\n");
            snprintf(out, n, "%.*s", (int)len, v);
            return out[0] != 0;
        }
    }
    return false;
}
// a name that is safe in an address: letters, digits, '.', '-', '_', no start with '.'
static inline bool upd__name_ok(const char *s)
{
    return s[0] && s[0] != '.' &&
           strspn(s, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789.-_") == strlen(s);
}
// the list file; false = not a list file, or a value that cannot be right
static inline bool upd_parse(const char *text, upd_info_t *o)
{
    char size[16];
    memset(o, 0, sizeof *o);
    if (!upd__value(text, "ver", o->ver, sizeof o->ver) || !upd__value(text, "file", o->file, sizeof o->file) ||
        !upd__value(text, "size", size, sizeof size)) {
        return false;
    }
    upd__value(text, "notes", o->notes, sizeof o->notes);
    o->size = atoi(size);
    return upd__name_ok(o->ver) && upd__name_ok(o->file) && o->size > 65536 && o->size < 16 * 1024 * 1024;
}

// the time of a DEV build in its version "DEV-<YYMMDDhhmmss>-<random>" (0 = not a DEV build)
static inline uint64_t upd__dev_time(const char *v)
{
    if (strncmp(v, "DEV-", 4) || strspn(v + 4, "0123456789") != 12) {
        return 0;
    }
    return strtoull(v + 4, NULL, 10);
}
// true when the version b is newer than a: two DEV builds by their time, two releases by their numbers. A DEV build and
// a release have no order: false
static inline bool upd_newer(const char *a, const char *b)
{
    const uint64_t ta = upd__dev_time(a), tb = upd__dev_time(b);
    if (ta || tb) {
        return ta && tb && tb > ta;
    }
    int x[3] = {0}, y[3] = {0};
    if (sscanf(a, "%d.%d.%d", &x[0], &x[1], &x[2]) != 3 || sscanf(b, "%d.%d.%d", &y[0], &y[1], &y[2]) != 3) {
        return false;
    }
    for (int i = 0; i < 3; i++) {
        if (x[i] != y[i]) {
            return y[i] > x[i];
        }
    }
    return false;
}
// the time of a DEV build (UTC epoch seconds; 0 = not a DEV build)
static inline int64_t upd_dev_epoch(const char *v)
{
    const uint64_t t = upd__dev_time(v);
    const int mo = (int)(t / 100000000 % 100), d = (int)(t / 1000000 % 100);
    if (!t || mo < 1 || mo > 12 || d < 1 || d > 31) {
        return 0;
    }
    return tz_days(2000 + (int)(t / 10000000000), mo, d) * 86400 + (int64_t)(t / 10000 % 100) * 3600 +
           (int64_t)(t / 100 % 100) * 60 + (int64_t)(t % 100);
}
// the short text of a version: "23 DEC 04:58" (the time of a DEV build, moved by off seconds), else the version
static inline void upd_ver_text(const char *v, int64_t off, char *o, size_t n)
{
    static const char *const M[12] = {"JAN", "FEB", "MAR", "APR", "MAY", "JUN",
                                      "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"};
    const int64_t t = upd_dev_epoch(v);
    tz_tm_t m;
    if (!t) {
        snprintf(o, n, "%s", v);
        return;
    }
    tz_split(t + off, &m);
    snprintf(o, n, "%d %s %02d:%02d", m.d, M[m.mo - 1], m.h, m.mi);
}

// the address i (0, 1) of the setting; false = there is none, or it is no http or https address
static inline bool upd_url(const char *urls, int i, char *o, size_t n)
{
    const char *p = urls;
    while (i-- > 0) {
        p = strchr(p, ',');
        if (!p) {
            return false;
        }
        p++;
    }
    size_t len = strcspn(p, ",");
    while (len && p[len - 1] == '/') {
        len--;
    }
    if (len < 10 || len >= n || (strncmp(p, "http://", 7) && strncmp(p, "https://", 8)) ||
        strcspn(p, " \"\\<>\t\r\n") < len) {
        return false;
    }
    snprintf(o, n, "%.*s", (int)len, p);
    return true;
}
// a setting that the board takes: one or two good addresses
static inline bool upd_urls_ok(const char *urls)
{
    char u[UPD_URL];
    const char *c = strchr(urls, ',');
    return strlen(urls) < UPD_URL && upd_url(urls, 0, u, sizeof u) &&
           (!c || (upd_url(urls, 1, u, sizeof u) && !strchr(c + 1, ',')));
}

#define UPD_NIGHT_S (3 * 3600 + 600)  // the night install: 03:10 local time
// the seconds from the local time now to the next night install (1 .. 86400)
static inline int upd_night_wait(int64_t local)
{
    const int d = UPD_NIGHT_S - (int)((local % 86400 + 86400) % 86400);
    return d > 0 ? d : d + 86400;
}
