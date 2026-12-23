// The unit test of the packets of the iPhone link (main/ios_proto.c): the ANCS Notification Source, the requests of the
// Control Point (byte for byte, as the ANCS Specification frames them), the Data Source answers that come in parts (and
// a bad one), a long UTF-8 text cut at a whole character, the AMS Entity Updates, the CTS time and its zone, the words
// of a failed pairing.
// Build and run: python tests/unit/run.py
#include <stdio.h>
#include <string.h>
#include "ios_proto.h"

static int s_fail;
#define CHECK(c)                                                                                                       \
    do {                                                                                                               \
        if (!(c)) {                                                                                                    \
            printf("FAIL line %d: %s\n", __LINE__, #c);                                                                \
            s_fail++;                                                                                                  \
        }                                                                                                              \
    } while (0)

static void test_ns(void)
{
    const uint8_t p[8] = {
            ANCS_EV_ADDED, ANCS_F_PRE_EXISTING | ANCS_F_NEGATIVE, ANCS_CAT_INCOMING_CALL, 2, 0x78, 0x56, 0x34, 0x12};
    ancs_ns_t ns;
    CHECK(ancs_ns_parse(p, 8, &ns));
    CHECK(ns.event == ANCS_EV_ADDED && ns.category == ANCS_CAT_INCOMING_CALL && ns.count == 2);
    CHECK(ns.flags == (ANCS_F_PRE_EXISTING | ANCS_F_NEGATIVE));
    CHECK(ns.uid == 0x12345678u);
    CHECK(!ancs_ns_parse(p, 7, &ns));  // (short)
    const uint8_t bad[8] = {9};
    CHECK(!ancs_ns_parse(bad, 8, &ns));  // (no such event)
}

// Get Notification Attributes, as the ANCS Specification frames it: CommandID 0, NotificationUID (4 bytes, little
// endian), then the attribute IDs; Title (1) and Message (3) need a max length (2 bytes, little endian), the others
// none. The answer of the Data Source: CommandID, the UID, then each attribute as ID, length (2 bytes LE), value.
static void test_framing(void)
{
    uint8_t b[ANCS_REQ_MAX];
    const uint8_t want[] = {0, 0xEF, 0xBE, 0xAD, 0xDE, 0, 1, ANCS_TITLE - 1, 0, 3, ANCS_MSG - 1, 0, 5, 6, 7};
    CHECK(ancs_req_notif(b, sizeof b, 0xDEADBEEFu) == (int)sizeof want);
    CHECK(!memcmp(b, want, sizeof want));
    // a length of 256 or more goes into the second byte
    CHECK(ANCS_MSG - 1 < 256);
    // the answer to that request, in packets of an MTU of 185 (182 bytes each) with a Message of 300 bytes cut by
    // the phone to 159: the parser waits for the last attribute, then gives each field
    uint8_t a[ANCS_DS_MAX];
    int n = 0;
    memcpy(a, want, 5);  // (CommandID and the UID)
    n = 5;
    const uint8_t app[] = {0, 9, 0, 'c', 'o', 'm', '.', 'a', '.', 'B', 'c', 'd'};
    memcpy(a + n, app, sizeof app);
    n += sizeof app;
    a[n++] = 1, a[n++] = 2, a[n++] = 0, a[n++] = 'H', a[n++] = 'i';
    a[n++] = 3, a[n++] = ANCS_MSG - 1, a[n++] = 0;
    memset(a + n, 'm', ANCS_MSG - 1);
    n += ANCS_MSG - 1;
    a[n++] = 5, a[n++] = 0, a[n++] = 0;
    a[n++] = 6, a[n++] = 0, a[n++] = 0;
    a[n++] = 7, a[n++] = 1, a[n++] = 0, a[n++] = 'X';
    ancs_ds_t s;
    ancs_ds_begin(&s, ANCS_CMD_NOTIF_ATTRS, ANCS_NOTIF_NATTR);
    int r = 0;
    for (int p = 0; p < n; p += 182) {
        const int k = n - p < 182 ? n - p : 182;
        r = ancs_ds_feed(&s, a + p, k);
        CHECK(p + k == n ? r == 1 : r == 0);
    }
    ancs_notif_t nt;
    CHECK(r == 1 && ancs_ds_notif(&s, &nt));
    CHECK(nt.uid == 0xDEADBEEFu && !strcmp(nt.app_id, "com.a.Bcd") && !strcmp(nt.title, "Hi"));
    CHECK(strlen(nt.message) == ANCS_MSG - 1 && !nt.pos[0] && !strcmp(nt.neg, "X"));
    // an answer that stops before the last attribute: not complete (the link waits, then gives up: WAIT_MS)
    ancs_ds_begin(&s, ANCS_CMD_NOTIF_ATTRS, ANCS_NOTIF_NATTR);
    CHECK(ancs_ds_feed(&s, a, n - 1) == 0);
}

static void test_pairing_words(void)
{
    CHECK(!strcmp(ble_enc_error_text(13), "SMP timeout: no pairing within 30 s"));
    CHECK(strstr(ble_enc_error_text(0x206), "forgot the bond") != NULL);
    CHECK(!strcmp(ble_enc_error_text(0x408), "unspecified reason"));
    CHECK(!strcmp(ble_enc_error_text(0x305), "pairing not supported"));
    CHECK(!strcmp(ble_enc_error_text(0x4F0), "an SMP reason"));
    CHECK(!strcmp(ble_enc_error_text(7), "unknown"));
}

static void test_requests(void)
{
    uint8_t b[ANCS_REQ_MAX];
    int n = ancs_req_notif(b, sizeof b, 0x01020304);
    CHECK(n == 15);
    CHECK(b[0] == ANCS_CMD_NOTIF_ATTRS && b[1] == 4 && b[4] == 1);
    CHECK(b[12] == 5);                                                                  // (the date)
    CHECK(b[5] == 0 && b[6] == 1 && b[7] == ANCS_TITLE - 1 && b[8] == 0 && b[9] == 3);  // app, title + its max
    CHECK(ancs_req_notif(b, 10, 1) == 0);
    n = ancs_req_app(b, sizeof b, "com.apple.MobileSMS");
    CHECK(n == 1 + 19 + 1 + 1 && b[0] == ANCS_CMD_APP_ATTRS && b[20] == 0 && b[21] == 0);
    CHECK(ancs_req_app(b, sizeof b, "") == 0);
    n = ancs_req_action(b, sizeof b, 7, ANCS_ACT_NEGATIVE);
    CHECK(n == 6 && b[0] == ANCS_CMD_ACTION && b[1] == 7 && b[5] == ANCS_ACT_NEGATIVE);
}

// an attribute into p: id, length (LE), the bytes
static int put_attr(uint8_t *p, int id, const char *s)
{
    const int l = (int)strlen(s);
    p[0] = (uint8_t)id;
    p[1] = (uint8_t)l;
    p[2] = (uint8_t)(l >> 8);
    memcpy(p + 3, s, (size_t)l);
    return 3 + l;
}

static void test_ds_notif(void)
{
    uint8_t a[400];
    int n = 0;
    a[n++] = ANCS_CMD_NOTIF_ATTRS;
    a[n++] = 0x2A, a[n++] = 0, a[n++] = 0, a[n++] = 0;
    n += put_attr(a + n, 0, "com.apple.mobilephone");
    n += put_attr(a + n, 1, "Mario Rossi");
    n += put_attr(a + n, 3, "Incoming call");
    n += put_attr(a + n, 5, "20261220T150405");
    n += put_attr(a + n, 6, "Answer");
    n += put_attr(a + n, 7, "Decline");
    ancs_ds_t s;
    ancs_ds_begin(&s, ANCS_CMD_NOTIF_ATTRS, ANCS_NOTIF_NATTR);
    // three parts (an MTU of 23: 20 bytes in a packet)
    int r = 0, p = 0;
    while (p < n) {
        const int k = n - p < 20 ? n - p : 20;
        r = ancs_ds_feed(&s, a + p, k);
        p += k;
        CHECK(p == n ? r == 1 : r == 0);
    }
    ancs_notif_t nt;
    CHECK(ancs_ds_notif(&s, &nt));
    CHECK(nt.uid == 0x2A);
    CHECK(!strcmp(nt.app_id, "com.apple.mobilephone"));
    CHECK(!strcmp(nt.title, "Mario Rossi") && !strcmp(nt.message, "Incoming call"));
    CHECK(!strcmp(nt.pos, "Answer") && !strcmp(nt.neg, "Decline"));
    CHECK(!strcmp(nt.date, "20261220T150405"));
    // an empty attribute (length 0) is a whole attribute
    n = 0;
    a[n++] = ANCS_CMD_NOTIF_ATTRS;
    a[n++] = 1, a[n++] = 0, a[n++] = 0, a[n++] = 0;
    n += put_attr(a + n, 0, "x");
    n += put_attr(a + n, 1, "");
    n += put_attr(a + n, 3, "m");
    n += put_attr(a + n, 5, "");
    n += put_attr(a + n, 6, "");
    ancs_ds_begin(&s, ANCS_CMD_NOTIF_ATTRS, ANCS_NOTIF_NATTR);
    CHECK(ancs_ds_feed(&s, a, n) == 0);  // (5 of 6)
    n = put_attr(a, 7, "");
    CHECK(ancs_ds_feed(&s, a, n) == 1);
    // the answer of another command: bad
    ancs_ds_begin(&s, ANCS_CMD_NOTIF_ATTRS, ANCS_NOTIF_NATTR);
    a[0] = ANCS_CMD_APP_ATTRS;
    CHECK(ancs_ds_feed(&s, a, 3) == -1);
    CHECK(ancs_ds_feed(&s, a, 3) == 0);  // (no wait after a bad answer)
}

static void test_ds_app_and_utf8(void)
{
    uint8_t a[300];
    int n = 0;
    a[n++] = ANCS_CMD_APP_ATTRS;
    memcpy(a + n, "net.whatsapp.WhatsApp", 22);  // (with its 0)
    n += 22;
    n += put_attr(a + n, 0, "WhatsApp");
    ancs_ds_t s;
    ancs_ds_begin(&s, ANCS_CMD_APP_ATTRS, 1);
    CHECK(ancs_ds_feed(&s, a, 10) == 0);  // (the app id is not whole yet)
    CHECK(ancs_ds_feed(&s, a + 10, n - 10) == 1);
    char id[ANCS_APP_ID], name[32];
    CHECK(ancs_ds_app(&s, id, sizeof id, name, sizeof name));
    CHECK(!strcmp(id, "net.whatsapp.WhatsApp") && !strcmp(name, "WhatsApp"));
    // a title of 70 bytes with a 2-byte letter across the cut (63 bytes + 0): the letter goes out whole
    char t[80];
    memset(t, 'a', 62);
    t[62] = (char)0xC3, t[63] = (char)0xA8;  // "è" at bytes 62..63
    memset(t + 64, 'b', 6);
    t[70] = 0;
    n = 0;
    a[n++] = ANCS_CMD_NOTIF_ATTRS;
    a[n++] = 0, a[n++] = 0, a[n++] = 0, a[n++] = 0;
    n += put_attr(a + n, 0, "a");
    n += put_attr(a + n, 1, t);
    n += put_attr(a + n, 3, "");
    n += put_attr(a + n, 5, "");
    n += put_attr(a + n, 6, "");
    n += put_attr(a + n, 7, "");
    ancs_ds_begin(&s, ANCS_CMD_NOTIF_ATTRS, ANCS_NOTIF_NATTR);
    CHECK(ancs_ds_feed(&s, a, n) == 1);
    ancs_notif_t nt;
    CHECK(ancs_ds_notif(&s, &nt));
    CHECK(strlen(nt.title) == 62);
    // too long for the buffer: bad
    uint8_t big[ANCS_DS_MAX + 1] = {ANCS_CMD_NOTIF_ATTRS};
    ancs_ds_begin(&s, ANCS_CMD_NOTIF_ATTRS, ANCS_NOTIF_NATTR);
    CHECK(ancs_ds_feed(&s, big, sizeof big) == -1);
}

static void test_ams(void)
{
    media_now_t m;
    ams_reset(&m);
    CHECK(m.state == -1 && m.volume == -1 && !m.title[0]);
    const uint8_t title[] = {2, 2, 0, 'S', 'o', 'n', 'g'};
    CHECK(ams_apply(&m, title, sizeof title) && !strcmp(m.title, "Song"));
    CHECK(!ams_apply(&m, title, sizeof title));  // (no change)
    const uint8_t artist[] = {2, 0, 1, 'A'};     // (flag 1: truncated; the text stays)
    CHECK(ams_apply(&m, artist, sizeof artist) && !strcmp(m.artist, "A"));
    const uint8_t info[] = {0, 1, 0, '1', ',', '1', '.', '0', ',', '3', '4', '.', '5'};
    CHECK(ams_apply(&m, info, sizeof info) && m.state == MEDIA_PLAYING && m.pos == 34.5f);
    CHECK(!ams_apply(&m, info, sizeof info));
    const uint8_t stop[] = {0, 1, 0, '0', ',', '0', '.', '0', ',', '4', '0'};
    CHECK(ams_apply(&m, stop, sizeof stop) && m.state == MEDIA_PAUSED && m.pos == 40);
    const uint8_t dur[] = {2, 3, 0, '2', '1', '3', '.', '5'};
    CHECK(ams_apply(&m, dur, sizeof dur) && m.dur == 213.5f && !ams_apply(&m, dur, sizeof dur));
    const uint8_t none[] = {0, 1, 0};  // (no player)
    CHECK(ams_apply(&m, none, sizeof none) && m.state == -1 && m.pos < 0);
    const uint8_t vol[] = {0, 2, 0, '0', '.', '7', '5'};
    CHECK(ams_apply(&m, vol, sizeof vol) && m.volume == 75);
    const uint8_t player[] = {0, 0, 0, 'M', 'u', 's', 'i', 'c'};
    CHECK(ams_apply(&m, player, sizeof player) && !strcmp(m.player, "Music"));
    const uint8_t queue[] = {1, 0, 0, '3'};  // (the queue: not used)
    CHECK(!ams_apply(&m, queue, sizeof queue));
    CHECK(!ams_apply(&m, title, 2));
    CHECK(AMS_REG_PLAYER[0] == 0 && AMS_REG_TRACK[0] == 2 && AMS_REG_TRACK[4] == 3);
}

static void test_cts(void)
{
    // 2026-12-20 15:04:05 (local), a Sunday
    const uint8_t ct[10] = {0xEA, 0x07, 12, 20, 15, 4, 5, 7, 0, 1};
    cts_time_t t;
    CHECK(cts_parse(ct, sizeof ct, &t));
    CHECK(t.y == 2026 && t.mo == 12 && t.d == 20 && t.h == 15 && t.mi == 4 && t.s == 5);
    CHECK(cts_epoch(&t) == 1797779045LL);
    int off = 0;
    const uint8_t cet[2] = {4, 0};  // UTC+1, no DST
    CHECK(cts_lti_parse(cet, 2, &off) && off == 3600);
    const uint8_t cest[2] = {4, 4};  // UTC+1 and DST: +2 h
    CHECK(cts_lti_parse(cest, 2, &off) && off == 7200);
    const uint8_t west[2] = {(uint8_t)-20, 255};  // UTC-5, DST not known
    CHECK(cts_lti_parse(west, 2, &off) && off == -18000);
    const uint8_t unk[2] = {0x80, 0};
    CHECK(!cts_lti_parse(unk, 2, &off));
    const uint8_t bad[7] = {0xEA, 0x07, 13, 1, 0, 0, 0};
    CHECK(!cts_parse(bad, 7, &t));
    CHECK(!cts_parse(ct, 6, &t));
    // the date of an ANCS notice
    CHECK(ancs_date_parse("20261220T150405", &t) && cts_epoch(&t) == 1797779045LL);
    CHECK(!ancs_date_parse("20261220 150405", &t));
    CHECK(!ancs_date_parse("2026122T150405", &t));
    CHECK(!ancs_date_parse("20261320T150405", &t));
    CHECK(!ancs_date_parse("", &t));
}

int main(void)
{
    test_ns();
    test_requests();
    test_framing();
    test_pairing_words();
    test_ds_notif();
    test_ds_app_and_utf8();
    test_ams();
    test_cts();
    if (s_fail) {
        printf("IOS PROTO: %d FAILED\n", s_fail);
        return 1;
    }
    printf("IOS PROTO OK\n");
    return 0;
}
