// The unit test of the filter of the iPhone notices (main/notify_filter_core.h: the decision for a notice, the list of
// the apps with its LRU order, the DO NOT DISTURB window across midnight, its store value and the presets of the older
// firmware) and of the key of the WPA2 hotspot of the route (main/hotspot_pass.h: its length and its alphabet).
// Build and run: python tests/unit/run.py
#include <stdio.h>
#include <string.h>
#include "notify_filter_core.h"
#include "hotspot_pass.h"

static int s_fail;
#define CHECK(c)                                                                                                       \
    do {                                                                                                               \
        if (!(c)) {                                                                                                    \
            printf("FAIL line %d: %s\n", __LINE__, #c);                                                                \
            s_fail++;                                                                                                  \
        }                                                                                                              \
    } while (0)

static void test_decide(void)
{
    CHECK(nf_decide(NF_ON, false) == NF_ON);
    CHECK(nf_decide(NF_ON, true) == NF_LIST);  // (on the phone before, silent, or changed: as before, quiet)
    CHECK(nf_decide(NF_LIST, false) == NF_LIST);
    CHECK(nf_decide(NF_LIST, true) == NF_LIST);
    CHECK(nf_decide(NF_OFF, false) == NF_OFF);
    CHECK(nf_decide(NF_OFF, true) == NF_OFF);
    CHECK(nf_parse("on") == NF_ON && nf_parse("list") == NF_LIST && nf_parse("off") == NF_OFF);
    CHECK(nf_parse("ON") < 0 && nf_parse("") < 0 && nf_parse("lists") < 0);
    CHECK(!strcmp(nf_name_of(NF_ON), "on") && !strcmp(nf_name_of(NF_LIST), "list") &&
          !strcmp(nf_name_of(NF_OFF), "off"));
}

static void test_list(void)
{
    static nf_list_t l;
    memset(&l, 0, sizeof l);
    // a new app is ON; the count and the time; the name only when the phone gives one
    CHECK(nf_seen(&l, "com.apple.MobileSMS", NULL, true, 1797890000) == NF_ON);
    CHECK(l.n == 1 && l.a[0].n == 1 && l.a[0].last == 1797890000 && !l.a[0].name[0]);
    CHECK(nf_seen(&l, "com.apple.MobileSMS", "Messages", false, 1797890100) == NF_ON);
    CHECK(l.a[0].n == 1 && l.a[0].last == 1797890000 && !strcmp(l.a[0].name, "Messages"));  // (a change: no count)
    CHECK(nf_seen(&l, "com.apple.MobileSMS", "", true, 0) == NF_ON);
    CHECK(l.a[0].n == 2 && l.a[0].last == 1797890000 && !strcmp(l.a[0].name, "Messages"));  // (no time: the last one)
    // the filter of an app; an id that the list does not have yet goes in
    CHECK(nf_set(&l, "com.apple.MobileSMS", NF_OFF));
    CHECK(nf_seen(&l, "com.apple.MobileSMS", NULL, true, 1797890200) == NF_OFF);
    CHECK(nf_set(&l, "net.whatsapp.WhatsApp", NF_LIST) && l.n == 2 && l.a[1].n == 0 && l.a[1].last == 0);
    CHECK(nf_filter(&l, "net.whatsapp.WhatsApp") == NF_LIST && nf_filter(&l, "x.y") == NF_ON && l.n == 2);
    CHECK(!nf_set(&l, "x.y", 3) && !nf_set(&l, "x.y", -1) && l.n == 2);
    // bad ids: no entry, the filter ON
    CHECK(!nf_set(&l, "", NF_OFF) && !nf_set(&l, "a\"b", NF_OFF) && !nf_set(&l, "a b", NF_OFF));
    char longid[NF_ID + 1];
    memset(longid, 'a', NF_ID);
    longid[NF_ID] = 0;
    CHECK(nf_seen(&l, longid, NULL, true, 1) == NF_ON && l.n == 2);
    longid[NF_ID - 1] = 0;  // (NF_ID - 1 characters: it fits)
    CHECK(nf_id_ok(longid));
    // a long UTF-8 name is cut at a whole character
    CHECK(nf_seen(&l, "com.x",
                  "\xd7\x90\xd7\x91\xd7\x92\xd7\x93\xd7\x94\xd7\x95\xd7\x96\xd7\x97\xd7\x98\xd7\x99\xd7\x9a\xd7\x9b",
                  false, 0) == NF_ON);
    const int x = nf_find(&l, "com.x");
    CHECK(x >= 0 && strlen(l.a[x].name) == 22);  // (11 letters of 2 bytes in 23 bytes)

    // THE LRU: the list is full; a new app pushes out the least recently used app with the default filter, not one
    // with a choice of the user (OFF, LIST)
    memset(&l, 0, sizeof l);
    char id[32];
    for (int i = 0; i < NF_MAX; i++) {
        snprintf(id, sizeof id, "app.%d", i);
        nf_seen(&l, id, NULL, true, 100 + (uint32_t)i);
    }
    CHECK(l.n == NF_MAX);
    CHECK(nf_set(&l, "app.0", NF_OFF));     // (app.0: a choice, and now the newest)
    nf_seen(&l, "app.1", NULL, true, 500);  // (app.1: the newest)
    nf_seen(&l, "new.a", NULL, true, 600);  // the oldest with no choice: app.2
    CHECK(l.n == NF_MAX && nf_find(&l, "app.2") < 0 && nf_find(&l, "new.a") >= 0);
    CHECK(nf_find(&l, "app.0") >= 0 && nf_find(&l, "app.1") >= 0 && nf_find(&l, "app.3") >= 0);
    const int na = nf_find(&l, "new.a");
    CHECK(l.a[na].n == 1 && l.a[na].f == NF_ON && !l.a[na].name[0]);  // (a fresh entry, no data of app.2)
    nf_seen(&l, "new.b", NULL, true, 700);                            // then app.3
    CHECK(nf_find(&l, "app.3") < 0 && nf_find(&l, "new.b") >= 0);
    // each app has a choice: the least recently used app goes
    for (int i = 0; i < l.n; i++) {
        l.a[i].f = NF_LIST;
    }
    const int app0 = nf_find(&l, "app.0");
    l.a[app0].use = 0;  // (app.0: the oldest now)
    nf_seen(&l, "new.c", NULL, true, 800);
    CHECK(nf_find(&l, "app.0") < 0 && nf_find(&l, "new.c") >= 0 && l.n == NF_MAX);
}

static void test_remove(void)
{
    static nf_list_t l;
    memset(&l, 0, sizeof l);
    uint8_t o[NF_MAX];
    CHECK(nf_order(&l, o) == 0);
    nf_seen(&l, "a.a", "A", true, 10);
    nf_seen(&l, "b.b", "B", true, 20);
    nf_seen(&l, "c.c", "C", true, 30);
    nf_set(&l, "a.a", NF_OFF);  // (a.a: used last now)
    CHECK(nf_order(&l, o) == 3 && o[0] == 0 && o[1] == 2 && o[2] == 1);
    CHECK(nf_remove(&l, "a.a") && l.n == 2 && nf_find(&l, "a.a") < 0);
    CHECK(!strcmp(l.a[0].id, "b.b") && !strcmp(l.a[1].name, "C") && l.a[1].last == 30);
    CHECK(nf_order(&l, o) == 2 && o[0] == 1 && o[1] == 0);
    CHECK(!nf_remove(&l, "a.a") && !nf_remove(&l, "") && !nf_remove(&l, NULL) && l.n == 2);
    CHECK(nf_seen(&l, "a.a", NULL, true, 40) == NF_ON && l.a[2].n == 1);  // (it comes back as a new app)
    // the last one of a full list
    memset(&l, 0, sizeof l);
    char id[32];
    for (int i = 0; i < NF_MAX; i++) {
        snprintf(id, sizeof id, "app.%d", i);
        nf_seen(&l, id, NULL, true, 1);
    }
    CHECK(nf_order(&l, o) == NF_MAX && o[0] == NF_MAX - 1 && o[NF_MAX - 1] == 0);
    CHECK(nf_remove(&l, id) && l.n == NF_MAX - 1 && nf_find(&l, "app.0") == 0);
}

static void test_dnd(void)
{
    nf_dnd_t w = {true, 22 * 60, 7 * 60};  // across midnight
    CHECK(nf_dnd_in(&w, 22 * 60) && nf_dnd_in(&w, 23 * 60 + 59) && nf_dnd_in(&w, 0) && nf_dnd_in(&w, 6 * 60 + 59));
    CHECK(!nf_dnd_in(&w, 7 * 60) && !nf_dnd_in(&w, 12 * 60) && !nf_dnd_in(&w, 22 * 60 - 1));
    w = (nf_dnd_t){true, 13 * 60, 14 * 60 + 30};  // in one day
    CHECK(nf_dnd_in(&w, 13 * 60) && nf_dnd_in(&w, 14 * 60 + 29));
    CHECK(!nf_dnd_in(&w, 14 * 60 + 30) && !nf_dnd_in(&w, 12 * 60 + 59) && !nf_dnd_in(&w, 0));
    w = (nf_dnd_t){true, 0, 0};  // from == to: no window
    CHECK(!nf_dnd_in(&w, 0) && !nf_dnd_in(&w, 720));
    w = (nf_dnd_t){false, 22 * 60, 7 * 60};  // off
    CHECK(!nf_dnd_in(&w, 23 * 60));
    w = (nf_dnd_t){true, 0, NF_DAY - 1};  // all day but the last minute
    CHECK(nf_dnd_in(&w, 0) && nf_dnd_in(&w, NF_DAY - 2) && !nf_dnd_in(&w, NF_DAY - 1));
    CHECK(!nf_dnd_in(&w, -1) && !nf_dnd_in(&w, NF_DAY));

    // the store value
    nf_dnd_t r;
    w = (nf_dnd_t){true, 1320, 420};
    CHECK(nf_dnd_unpack(nf_dnd_pack(&w), &r) && r.on && r.from == 1320 && r.to == 420);
    w = (nf_dnd_t){false, NF_DAY - 1, 0};
    CHECK(nf_dnd_unpack(nf_dnd_pack(&w), &r) && !r.on && r.from == NF_DAY - 1 && r.to == 0);
    CHECK(!nf_dnd_unpack(0, &r));                             // (no window saved)
    CHECK(!nf_dnd_unpack(NF_DND_SAVED | (1500u << 11), &r));  // (from past the day)
    CHECK(!nf_dnd_unpack(NF_DND_SAVED | 1500u, &r));          // (to past the day)
    // the presets of the older firmware
    r = nf_dnd_from_preset(0);
    CHECK(r.on && r.from == 23 * 60 && r.to == 7 * 60);
    r = nf_dnd_from_preset(1);
    CHECK(r.on && r.from == 22 * 60 && r.to == 8 * 60);
    r = nf_dnd_from_preset(2);
    CHECK(!r.on);
    r = nf_dnd_from_preset(7);  // (a bad value: the default, as notify_dnd() read it)
    CHECK(r.on && r.from == 23 * 60 && r.to == 7 * 60);
}

static void test_pass(void)
{
    CHECK(strlen(HS_ALPHABET) == 32);
    for (const char *p = HS_ALPHABET; *p; p++) {
        CHECK(!strchr("0O1lIo", *p));      // (no character that a person mixes up)
        CHECK(strchr(p + 1, *p) == NULL);  // (each one time: no bias)
        CHECK((*p >= 'a' && *p <= 'z') || (*p >= '2' && *p <= '9'));
    }
    uint8_t rnd[HS_PASS_LEN];
    char out[HS_PASS_LEN + 2];
    int seen[32] = {0};
    for (int round = 0; round < 64; round++) {
        for (int i = 0; i < HS_PASS_LEN; i++) {
            rnd[i] = (uint8_t)(round * 37 + i * 11);
        }
        memset(out, 'X', sizeof out);
        hs_pass_make(out, rnd);
        CHECK(strlen(out) == HS_PASS_LEN);  // (8 to 63 characters: WPA2-PSK takes it)
        for (int i = 0; i < HS_PASS_LEN; i++) {
            const char *at = strchr(HS_ALPHABET, out[i]);
            CHECK(at != NULL);
            if (at) {
                seen[at - HS_ALPHABET]++;
            }
        }
    }
    for (int i = 0; i < 32; i++) {
        CHECK(seen[i] > 0);  // (each character of the alphabet comes)
    }
    // the byte maps to its low 5 bits: 0 and 256 - 32 give the same character
    rnd[0] = 0;
    hs_pass_make(out, rnd);
    const char c0 = out[0];
    rnd[0] = 224;
    hs_pass_make(out, rnd);
    CHECK(out[0] == c0 && c0 == 'a');
}

int main(void)
{
    test_decide();
    test_list();
    test_remove();
    test_dnd();
    test_pass();
    if (s_fail) {
        printf("test_notify_filter: %d FAILED\n", s_fail);
        return 1;
    }
    printf("test_notify_filter: OK\n");
    return 0;
}
