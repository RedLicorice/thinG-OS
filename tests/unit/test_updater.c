// The unit test of the pure part of the updater (main/updater_core.h): the list file, the order of two versions, the
// text of a version, the addresses of the server and the time of the night install.
// Build and run: python tests/unit/run.py
#include "updater_core.h"

static int s_fail;
#define CHECK(c)                                                                                                       \
    do {                                                                                                               \
        if (!(c)) {                                                                                                    \
            printf("FAIL line %d: %s\n", __LINE__, #c);                                                                \
            s_fail++;                                                                                                  \
        }                                                                                                              \
    } while (0)

#define V1 "DEV-261223035829-27ea52fc"
#define V2 "DEV-261223035830-00000000"

static void list_file(void)
{
    upd_info_t i;
    CHECK(upd_parse("ver=" V1 "\nfile=am175-" V1 ".bin\nsize=3028528\nnotes=The = sign, a line\n", &i));
    CHECK(!strcmp(i.ver, V1) && !strcmp(i.file, "am175-" V1 ".bin") && i.size == 3028528);
    CHECK(!strcmp(i.notes, "The = sign, a line"));
    CHECK(upd_parse("size=3028528\r\nver=1.2.3\r\nfile=a.bin", &i) && !i.notes[0]);  // (CR LF, no last line end)
    CHECK(!upd_parse("", &i));
    CHECK(!upd_parse("<html>not found</html>", &i));
    CHECK(!upd_parse("ver=1.2.3\nfile=a.bin\n", &i));                     // no size
    CHECK(!upd_parse("ver=1.2.3\nfile=../../x\nsize=3028528\n", &i));     // a path
    CHECK(!upd_parse("ver=1.2.3\nfile=http://x/a\nsize=3028528\n", &i));  // another address
    CHECK(!upd_parse("ver=1.2.3\nfile=a.bin\nsize=100\n", &i));           // too small
    CHECK(!upd_parse("ver=1.2.3\nfile=a.bin\nsize=99999999\n", &i));      // too big
    CHECK(!upd_parse("ver=1.2.3\nfile=a.bin\nsize=-1\n", &i));
    CHECK(!upd_parse("over=1.2.3\nfile=a.bin\nsize=3028528\n", &i));  // another name with the same end
}

static void versions(void)
{
    char t[24];
    CHECK(upd_newer(V1, V2) && !upd_newer(V2, V1) && !upd_newer(V1, V1));
    CHECK(upd_newer("1.0.7", "1.0.10") && upd_newer("1.9.9", "2.0.0") && !upd_newer("1.1.0", "1.0.9"));
    CHECK(!upd_newer("1.0.7", V1) && !upd_newer(V1, "9.9.9"));  // a release and a DEV build have no order
    CHECK(!upd_newer("x", "y"));
    upd_ver_text(V1, 0, t, sizeof t);
    CHECK(!strcmp(t, "23 DEC 03:58"));
    upd_ver_text("DEV-261231233000-00000000", 3600, t, sizeof t);  // (over the end of the year)
    CHECK(!strcmp(t, "1 JAN 00:30"));
    upd_ver_text("1.0.7", 3600, t, sizeof t);
    CHECK(!strcmp(t, "1.0.7"));
    upd_ver_text("DEV-269999999999-00000000", 0, t, sizeof t);
    CHECK(!strncmp(t, "DEV-", 4));
}

static void addresses(void)
{
    char u[UPD_URL];
    CHECK(upd_urls_ok("http://pc.local:8791") && upd_urls_ok("http://pc.local:8791/,https://a.example/b"));
    CHECK(upd_url("http://pc.local:8791/,https://a.example/b", 0, u, sizeof u) && !strcmp(u, "http://pc.local:8791"));
    CHECK(upd_url("http://pc.local:8791/,https://a.example/b", 1, u, sizeof u) && !strcmp(u, "https://a.example/b"));
    CHECK(!upd_url("http://pc.local:8791", 1, u, sizeof u));
    CHECK(upd_url_next("http://pc.local:8791,http://a.example", 0) == 1);
    CHECK(upd_url_next("http://pc.local:8791,http://a.example", 1) == 0 &&
          upd_url_next("http://pc.local:8791", 0) == 0);
    CHECK(!upd_urls_ok("") && !upd_urls_ok("ftp://pc.local/x") && !upd_urls_ok("http://"));
    CHECK(!upd_urls_ok("http://a b.local/") && !upd_urls_ok("http://pc.local,") && !upd_urls_ok("http://a.b.c,x"));
    CHECK(!upd_urls_ok("http://a.local,http://b.local,http://c.local"));
}

static void json(void)
{
    char b[200], c[40];
    size_t k = (size_t)snprintf(b, sizeof b, "{\"a\":1");
    k = upd_json_str(b, sizeof b, k, "n", "q\"b\\\n\xC3\xA8");
    CHECK(!strcmp(b, "{\"a\":1,\"n\":\"q\\\"b\\\\\\u000a\xC3\xA8\"") && k == strlen(b));
    k = upd_json_str(b, sizeof b, 0, "n", "ab\xE2\x82");  // (a letter that the end of the field cut)
    CHECK(!strcmp(b, ",\"n\":\"ab\""));
    k = upd_json_str(c, sizeof c, 0, "n", "0123456789012345678901234567890123456789");  // (no room: cut, still closed)
    CHECK(k < sizeof c - 1 && c[k - 1] == '"' && !c[k]);
    CHECK(upd_utf8_len("", 0) == 0 && upd_utf8_len("\xF0\x9F\x98\x80", 4) == 4 && upd_utf8_len("\xF0\x9F\x98", 3) == 0);
    CHECK(upd_percent(0, 0) == 0 && upd_percent(3877600, 3877600) == 100 && upd_percent(38775, 3877600) == 0);
}

static void night(void)
{
    CHECK(upd_night_wait(0) == UPD_NIGHT_S);
    CHECK(upd_night_wait(UPD_NIGHT_S - 1) == 1);
    CHECK(upd_night_wait(UPD_NIGHT_S) == 86400);  // (at the time itself: the next night)
    CHECK(upd_night_wait(86400 * 5 + 86399) == UPD_NIGHT_S + 1);
}

int main(void)
{
    list_file();
    versions();
    addresses();
    night();
    json();
    printf(s_fail ? "%d FAULTS\n" : "OK\n", s_fail);
    return s_fail != 0;
}
