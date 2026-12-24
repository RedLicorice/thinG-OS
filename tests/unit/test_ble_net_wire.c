// The unit test of the BLE NET wire format (main/ble_net_wire.c, version 1): the frames come back the same at each cut
// of the stream (each byte alone, each cut in two, cuts of a random length), IP frames before the HELLO of the phone
// are dropped, a later HELLO is told as a new start, the longest frames pass and one byte more is an error (BYE), a
// HELLO of another version or one that does not parse answers BYE, a BYE of the phone stops with no answer, unknown
// types are skipped; the queue of the board drops whole IP frames when it is full, keeps room for the control frames,
// and its stream (cut in notifications of 244 bytes, around the end of the ring) reads back as the same frames.
// Build and run: python tests/unit/run.py
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ble_net_wire.h"

static int s_fail;
#define CHECK(c)                                                                                                       \
    do {                                                                                                               \
        if (!(c)) {                                                                                                    \
            printf("FAIL line %d: %s\n", __LINE__, #c);                                                                \
            s_fail++;                                                                                                  \
        }                                                                                                              \
    } while (0)

// ---------------------------------------------------------------- what the receiver saw
#define LOG_MAX 64
typedef struct {
    char ev[LOG_MAX];  // H = hello, I = ip, B = stop with BYE, b = stop with no answer, A / a = active / not
    int ip_len[LOG_MAX];
    uint32_t ip_sum[LOG_MAX];
    int n;
} seen_t;

static uint32_t sum(const uint8_t *p, int n)
{
    uint32_t h = 2166136261u;
    for (int i = 0; i < n; i++) {
        h = (h ^ p[i]) * 16777619u;
    }
    return h;
}

static void on_hello(void *ctx, bool again)
{
    seen_t *s = ctx;
    if (s->n < LOG_MAX) {
        s->ev[s->n++] = again ? 'h' : 'H';
    }
}
static void on_ip(void *ctx, const uint8_t *p, int n)
{
    seen_t *s = ctx;
    if (s->n < LOG_MAX) {
        s->ip_len[s->n] = n;
        s->ip_sum[s->n] = sum(p, n);
        s->ev[s->n++] = 'I';
    }
}
static void on_stop(void *ctx, bool bye)
{
    seen_t *s = ctx;
    if (s->n < LOG_MAX) {
        s->ev[s->n++] = bye ? 'B' : 'b';
    }
}

static void on_active(void *ctx, bool on)
{
    seen_t *s = ctx;
    if (s->n < LOG_MAX) {
        s->ev[s->n++] = on ? 'A' : 'a';
    }
}

static bnw_rx_t s_rx;
static void rx_start(seen_t *s)
{
    memset(s, 0, sizeof *s);
    const bnw_rx_ops_t ops = {.hello = on_hello, .ip = on_ip, .stop = on_stop, .active = on_active, .ctx = s};
    bnw_rx_init(&s_rx, &ops);
}

// ---------------------------------------------------------------- a stream of frames
static uint8_t s_stream[8192];
static int s_sn;
static void put(uint8_t type, const uint8_t *p, int n)
{
    bnw_hdr(s_stream + s_sn, type, (uint16_t)n);
    if (n) {
        memcpy(s_stream + s_sn + BNW_HDR, p, (size_t)n);
    }
    s_sn += BNW_HDR + n;
}
static const uint8_t HELLO1[2] = {BNW_VERSION, 0};
static uint8_t s_big[BNW_MAX_IP + 128], s_ctrl[BNW_MAX_CTRL + 1];  // (s_big: a frame can start at an offset up to 100)

// HELLO, the longest IP frame, an unknown type with the longest payload, a STATE (only for the phone: skipped), an IP
// frame of one byte, a frame of an unknown type with no payload, BYE
static void make_stream(void)
{
    s_sn = 0;
    put(BNW_HELLO, HELLO1, 2);
    put(BNW_IP, s_big, BNW_MAX_IP);
    put(0x7F, s_ctrl, BNW_MAX_CTRL);
    put(BNW_STATE, s_ctrl, BNW_MAX_CTRL);
    put(BNW_IP, s_big + 7, 1);
    put(0x42, NULL, 0);
    put(BNW_BYE, NULL, 0);
}

static void check_stream(const seen_t *s, int line)
{
    const bool ok = s->n == 4 && !memcmp(s->ev, "HIIb", 4) && s->ip_len[1] == BNW_MAX_IP &&
                    s->ip_sum[1] == sum(s_big, BNW_MAX_IP) && s->ip_len[2] == 1 && s->ip_sum[2] == sum(s_big + 7, 1);
    if (!ok) {
        printf("FAIL line %d: the frames of the stream (%d events: %.*s)\n", line, s->n, s->n, s->ev);
        s_fail++;
    }
}

static void test_cuts(void)
{
    seen_t s;
    make_stream();
    rx_start(&s);  // all at once
    bnw_rx_feed(&s_rx, s_stream, s_sn);
    check_stream(&s, __LINE__);
    rx_start(&s);  // each byte alone
    for (int i = 0; i < s_sn; i++) {
        bnw_rx_feed(&s_rx, s_stream + i, 1);
    }
    check_stream(&s, __LINE__);
    int bad = 0;
    for (int cut = 0; cut <= s_sn; cut++) {  // each cut in two
        rx_start(&s);
        bnw_rx_feed(&s_rx, s_stream, cut);
        bnw_rx_feed(&s_rx, s_stream + cut, s_sn - cut);
        bad += !(s.n == 4 && !memcmp(s.ev, "HIIb", 4));
    }
    CHECK(bad == 0);
    srand(7);
    for (int run = 0; run < 200; run++) {  // writes of a random length (1 to 300 bytes, and empty ones)
        rx_start(&s);
        for (int i = 0; i < s_sn;) {
            int k = rand() % 301;
            k = k > s_sn - i ? s_sn - i : k;
            bnw_rx_feed(&s_rx, s_stream + i, k);
            i += k;
        }
        bad += !(s.n == 4 && !memcmp(s.ev, "HIIb", 4) && s.ip_sum[1] == sum(s_big, BNW_MAX_IP));
    }
    CHECK(bad == 0);
}

static void test_rules(void)
{
    seen_t s;
    // IP before the HELLO of the phone: dropped; the IP after it passes
    rx_start(&s);
    s_sn = 0;
    put(BNW_IP, s_big, 20);
    put(BNW_HELLO, HELLO1, 2);
    put(BNW_IP, s_big, 20);
    put(BNW_HELLO, HELLO1, 2);  // (a second HELLO: the phone started its relay again)
    put(BNW_IP, s_big, 20);
    bnw_rx_feed(&s_rx, s_stream, s_sn);
    CHECK(s.n == 4 && !memcmp(s.ev, "HIhI", 4));
    // a HELLO of another version: BYE, and the rest is not read
    rx_start(&s);
    const uint8_t v2[2] = {2, 0};
    s_sn = 0;
    put(BNW_HELLO, v2, 2);
    put(BNW_HELLO, HELLO1, 2);
    bnw_rx_feed(&s_rx, s_stream, s_sn);
    CHECK(s.n == 1 && s.ev[0] == 'B' && s_rx.stopped);
    // a HELLO that does not parse (1 byte): BYE; a longer one (flags and more): good
    rx_start(&s);
    s_sn = 0;
    put(BNW_HELLO, HELLO1, 1);
    bnw_rx_feed(&s_rx, s_stream, s_sn);
    CHECK(s.n == 1 && s.ev[0] == 'B');
    rx_start(&s);
    const uint8_t h3[3] = {BNW_VERSION, 0, 9};
    s_sn = 0;
    put(BNW_HELLO, h3, 3);
    bnw_rx_feed(&s_rx, s_stream, s_sn);
    CHECK(s.n == 1 && s.ev[0] == 'H');
    // one byte over the longest frame: BYE at the header, before the payload
    const uint8_t over[][3] = {{BNW_IP, 0x01, 0x05},     // 1281
                               {BNW_HELLO, 0x00, 0x01},  // 256
                               {BNW_STATE, 0x00, 0x01},  // 256
                               {0x99, 0x00, 0x01}};      // 256, an unknown type
    for (int i = 0; i < 4; i++) {
        rx_start(&s);
        bnw_rx_feed(&s_rx, HELLO1, 0);
        bnw_rx_feed(&s_rx, over[i], 3);
        CHECK(s.n == 1 && s.ev[0] == 'B');
    }
    // ACTIVE: only after the HELLO of the phone; one with no payload says nothing; a longer one (a later version) counts
    rx_start(&s);
    s_sn = 0;
    put(BNW_ACTIVE, (const uint8_t[]){1}, 1);
    put(BNW_HELLO, HELLO1, 2);
    put(BNW_ACTIVE, (const uint8_t[]){1}, 1);
    put(BNW_ACTIVE, NULL, 0);
    put(BNW_ACTIVE, (const uint8_t[]){0, 7}, 2);
    bnw_rx_feed(&s_rx, s_stream, s_sn);
    CHECK(s.n == 3 && !memcmp(s.ev, "HAa", 3));
    // BYE of the phone: a stop with no answer; nothing after it
    rx_start(&s);
    s_sn = 0;
    put(BNW_HELLO, HELLO1, 2);
    put(BNW_BYE, NULL, 0);
    put(BNW_IP, s_big, 10);
    bnw_rx_feed(&s_rx, s_stream, s_sn);
    CHECK(s.n == 2 && !memcmp(s.ev, "Hb", 2));
}

static void test_state(void)
{
    uint8_t p[BNW_MAX_CTRL];
    CHECK(bnw_state(p, true, "MINERVA") == 8 && p[0] == 1 && !memcmp(p + 1, "MINERVA", 7));
    CHECK(bnw_state(p, false, "") == 1 && p[0] == 0);
    CHECK(bnw_state(p, false, NULL) == 1);
    // a long id is cut before a character of two bytes that does not fit whole (253 x 'a', then 'é' at 254-255)
    char id[300];
    memset(id, 'a', 253);
    id[253] = (char)0xC3;
    id[254] = (char)0xA9;
    id[255] = 0;
    CHECK(bnw_state(p, true, id) == 254);
    uint8_t h[BNW_HDR];
    bnw_hdr(h, BNW_IP, 0x0500);
    CHECK(h[0] == 1 && h[1] == 0x00 && h[2] == 0x05);
}

static void test_ring(void)
{
    static uint8_t mem[4096];
    bnw_ring_t r;
    bnw_ring_init(&r, mem, sizeof mem);
    // IP frames go in while they leave BNW_RESERVE free: 4096 - 1024 = 3072 = 2 frames of 1283 and not a third
    CHECK(bnw_ring_frame(&r, BNW_IP, s_big, BNW_MAX_IP));
    CHECK(bnw_ring_frame(&r, BNW_IP, s_big, BNW_MAX_IP));
    CHECK(!bnw_ring_frame(&r, BNW_IP, s_big, BNW_MAX_IP));
    CHECK(r.len == 2 * (BNW_HDR + BNW_MAX_IP));  // (a frame that did not fit left nothing)
    CHECK(bnw_ring_frame(&r, BNW_IP, s_big, 400));
    CHECK(!bnw_ring_frame(&r, BNW_IP, s_big, 200));
    // the control frames take the reserve
    uint8_t st[BNW_MAX_CTRL];
    const int sn = bnw_state(st, true, "MINERVA");
    CHECK(bnw_ring_frame(&r, BNW_STATE, st, (uint16_t)sn));
    CHECK(bnw_ring_frame(&r, BNW_STATE, s_ctrl, BNW_MAX_CTRL));
    CHECK(bnw_ring_frame(&r, BNW_BYE, NULL, 0));
    // the stream in notifications of 244 bytes, while new frames go in around the end of the ring
    seen_t s;
    rx_start(&s);
    bnw_rx_feed(&s_rx, (const uint8_t[]){BNW_HELLO, 2, 0, BNW_VERSION, 0}, 5);  // (the reader takes IP frames)
    int pushed = 0;
    uint8_t note[244];
    for (int round = 0; round < 400; round++) {
        if (round < 300 && bnw_ring_frame(&r, BNW_IP, s_big + (round % 50), (uint16_t)(100 + round % 900))) {
            pushed++;
        }
        uint32_t k = 0;
        const uint8_t *p;
        while (k < sizeof note) {
            const uint32_t n = bnw_ring_seg(&r, k, &p);
            if (!n) {
                break;
            }
            const uint32_t take = n < sizeof note - k ? n : sizeof note - k;
            memcpy(note + k, p, take);
            k += take;
        }
        bnw_ring_drop(&r, k);
        if (k) {
            bnw_rx_feed(&s_rx, note, (int)k);
        }
    }
    CHECK(r.len == 0);
    // HELLO, the 3 IP frames, then (the BYE of the queue stopped the reader) nothing more
    CHECK(s.n == 5 && !memcmp(s.ev, "HIIIb", 5));
    CHECK(s.ip_len[1] == BNW_MAX_IP && s.ip_len[3] == 400);
    // the same without BYE: every queued IP frame comes back whole and in order
    bnw_ring_clear(&r);
    rx_start(&s);
    bnw_rx_feed(&s_rx, (const uint8_t[]){BNW_HELLO, 2, 0, BNW_VERSION, 0}, 5);
    pushed = 0;
    int got = 0, bad = 0;
    for (int round = 0; round < 3000; round++) {
        const int len = 1 + (round * 37) % BNW_MAX_IP;
        if (round < 2000 && bnw_ring_frame(&r, BNW_IP, s_big + round % 100, (uint16_t)len)) {
            pushed++;
        }
        const uint8_t *p;
        uint32_t k = 0;
        while (k < 244) {
            const uint32_t n = bnw_ring_seg(&r, k, &p);
            if (!n) {
                break;
            }
            const uint32_t take = n < 244 - k ? n : 244 - k;
            memcpy(note + k, p, take);
            k += take;
        }
        bnw_ring_drop(&r, k);
        s.n = 0;
        bnw_rx_feed(&s_rx, note, (int)k);
        for (int i = 0; i < s.n; i++) {
            bad += s.ev[i] != 'I' || s.ip_len[i] < 1;
            got++;
        }
    }
    CHECK(bad == 0);
    CHECK(pushed > 100 && got == pushed);
}

int main(void)
{
    for (int i = 0; i < (int)sizeof s_big; i++) {
        s_big[i] = (uint8_t)(i * 31 + 7);
    }
    for (int i = 0; i < (int)sizeof s_ctrl; i++) {
        s_ctrl[i] = (uint8_t)(i * 13 + 1);
    }
    test_cuts();
    test_rules();
    test_state();
    test_ring();
    if (s_fail) {
        printf("BLE NET WIRE: %d failures\n", s_fail);
        return 1;
    }
    printf("BLE NET WIRE OK\n");
    return 0;
}
