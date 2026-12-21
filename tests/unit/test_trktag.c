// The unit test of the tracker classifier (libs/trktag/trktag.h): advertising packets in the public layouts of each
// network (Apple Find My offline finding, Tile, Samsung SmartTag, Google Find Hub, DULT) and the packets that are NOT
// trackers (an iPhone, AirPods pairing, a plain Eddystone beacon), also cut or broken packets.
// Build and run: python tests/unit/run.py
#include <stdio.h>
#include <string.h>
#include "trktag/trktag.h"

static int s_fail;
#define CHECK(c)                                                                                                       \
    do {                                                                                                               \
        if (!(c)) {                                                                                                    \
            printf("FAIL line %d: %s\n", __LINE__, #c);                                                                \
            s_fail++;                                                                                                  \
        }                                                                                                              \
    } while (0)

// an Apple Find My packet of status st: 25 bytes (away from the owner) or 2 bytes (the owner is near)
static int apple(uint8_t *b, uint8_t st, bool away)
{
    static const uint8_t KEY[22] = {0x57, 0x36, 0x4d, 0xc7, 0xfb, 0x77, 0x86, 0x6c, 0x40, 0xc9, 0x10,
                                    0x76, 0x60, 0x3c, 0xb3, 0x7c, 0x1f, 0x59, 0xf9, 0x23, 0xab, 0x3a};
    int n = 0;
    b[n++] = away ? 0x1E : 0x07;
    b[n++] = 0xFF;
    b[n++] = 0x4C;
    b[n++] = 0x00;
    b[n++] = 0x12;
    b[n++] = away ? 0x19 : 0x02;
    b[n++] = st;
    if (away) {
        memcpy(b + n, KEY, sizeof KEY);
        n += sizeof KEY;
        b[n++] = 0x03;  // (bits 6-7 of byte 0 of the key)
    }
    b[n++] = 0x00;  // (the hint)
    return n;
}

static void test_apple(void)
{
    uint8_t b[31];
    int n = apple(b, 0x10, true);
    CHECK(n == 31);
    trk_tag_t t = trk_classify(b, n);
    CHECK(t.kind == TRK_AIRTAG && t.away && !t.near);
    n = apple(b, 0x14, false);  // (an AirTag next to its owner: the 2-byte payload)
    t = trk_classify(b, n);
    CHECK(t.kind == TRK_AIRTAG && t.near && !t.away);
    t = trk_classify(b, apple(b, 0x20, true));
    CHECK(t.kind == TRK_FINDMY && t.away);
    t = trk_classify(b, apple(b, 0x30, true));
    CHECK(t.kind == TRK_AIRPODS);
    t = trk_classify(b, apple(b, 0x00, true));  // an iPhone or a Mac with no network: not a tracker
    CHECK(t.kind == TRK_NONE);
    // an iPhone: the flags, then Nearby Info (0x10) and Handoff (0x0C) in one manufacturer data
    static const uint8_t PHONE[] = {0x02, 0x01, 0x1A, 0x11, 0xFF, 0x4C, 0x00, 0x10, 0x05, 0x0B,
                                    0x1C, 0x6A, 0x3A, 0x1E, 0x0C, 0x05, 0x98, 0x00, 0x1E, 0x2C, 0x7A};
    CHECK(trk_classify(PHONE, sizeof PHONE).kind == TRK_NONE);
    // AirPods Pro, proximity pairing (0x07): not Find My
    static const uint8_t PODS[] = {0x1E, 0xFF, 0x4C, 0x00, 0x07, 0x19, 0x01, 0x0E, 0x20, 0x55, 0x89,
                                   0x9F, 0x00, 0x03, 0x00, 0x96, 0x72, 0x71, 0x1A, 0xE6, 0xA9, 0x65,
                                   0x73, 0x7C, 0x80, 0xD8, 0x05, 0x03, 0x97, 0x73, 0xD1};
    CHECK(trk_classify(PODS, sizeof PODS).kind == TRK_NONE);
    // a Find My message after another Apple message
    static const uint8_t TWO[] = {0x0D, 0xFF, 0x4C, 0x00, 0x10, 0x03, 0x01, 0x02, 0x03, 0x12, 0x02, 0x24, 0x01, 0x00};
    t = trk_classify(TWO, 14);
    CHECK(t.kind == TRK_FINDMY && t.near);
    // another company with the same bytes: not Apple
    apple(b, 0x10, true);
    b[2] = 0x75;
    CHECK(trk_classify(b, 31).kind == TRK_NONE);
}

static void test_others(void)
{
    // Tile: the flags, the 16-bit service list (FEED), the service data of FEED
    static const uint8_t TILE[] = {0x02, 0x01, 0x06, 0x03, 0x03, 0xED, 0xFE, 0x0E, 0x16, 0xED, 0xFE, 0x02,
                                   0x00, 0x8A, 0x31, 0x5C, 0x0E, 0x77, 0x42, 0x19, 0xD3, 0x01};
    CHECK(trk_classify(TILE, sizeof TILE).kind == TRK_TILE);
    static const uint8_t TILE_OLD[] = {0x02, 0x01, 0x06, 0x03, 0x02, 0xEC, 0xFE};  // (FEEC, an older Tile)
    CHECK(trk_classify(TILE_OLD, sizeof TILE_OLD).kind == TRK_TILE);
    // Samsung SmartTag: the service data of FD5A
    static const uint8_t TAG[] = {0x02, 0x01, 0x06, 0x17, 0x16, 0x5A, 0xFD, 0x11, 0x00, 0x8C, 0x3B, 0x4E, 0x5A, 0x0F,
                                  0x19, 0xC2, 0x77, 0x01, 0x8E, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x42, 0x07};
    CHECK(trk_classify(TAG, sizeof TAG).kind == TRK_SMARTTAG);
    // Google Find Hub: the service data of FEAA, frame 0x40 (normal) or 0x41 (unwanted tracking protection: away)
    uint8_t g[28] = {0x02, 0x01, 0x06, 0x18, 0x16, 0xAA, 0xFE, 0x40};
    for (int i = 8; i < 28; i++) {
        g[i] = (uint8_t)(i * 37 + 11);
    }
    trk_tag_t t = trk_classify(g, sizeof g);
    CHECK(t.kind == TRK_GOOGLE && !t.away);
    g[7] = 0x41;
    t = trk_classify(g, sizeof g);
    CHECK(t.kind == TRK_GOOGLE && t.away);
    g[7] = 0x00;  // an Eddystone-UID beacon: not a tracker
    CHECK(trk_classify(g, sizeof g).kind == TRK_NONE);
    g[7] = 0x20;  // Eddystone-TLM
    CHECK(trk_classify(g, sizeof g).kind == TRK_NONE);
    // DULT: the service data of FCB2, the network id, the near-owner bit
    uint8_t d[] = {0x02, 0x01, 0x06, 0x0B, 0x16, 0xB2, 0xFC, 0x02, 0x01, 0xA1, 0xB2, 0xC3, 0xD4, 0xE5, 0xF6};
    t = trk_classify(d, sizeof d);
    CHECK(t.kind == TRK_DULT && t.near && !t.away);
    d[8] = 0x00;
    t = trk_classify(d, sizeof d);
    CHECK(t.kind == TRK_DULT && t.away);
    // both SmartTag and Tile in one list: the stronger sign wins
    static const uint8_t BOTH[] = {0x05, 0x03, 0xED, 0xFE, 0x5A, 0xFD};
    CHECK(trk_classify(BOTH, sizeof BOTH).kind == TRK_SMARTTAG);
    static const uint8_t BOTH2[] = {0x05, 0x03, 0x5A, 0xFD, 0xED, 0xFE};
    CHECK(trk_classify(BOTH2, sizeof BOTH2).kind == TRK_SMARTTAG);
}

static void test_broken(void)
{
    uint8_t b[31];
    const int n = apple(b, 0x10, true);
    for (int k = 0; k < n; k++) {  // each cut packet: no read past its end, and a cut Find My message is not one
        CHECK(trk_classify(b, k).kind == TRK_NONE);
    }
    static const uint8_t ZERO[] = {0x00, 0x00, 0x03, 0x03, 0xED, 0xFE};  // (a 0 length ends the packet)
    CHECK(trk_classify(ZERO, sizeof ZERO).kind == TRK_NONE);
    static const uint8_t LONG[] = {0x1F, 0x16, 0xED, 0xFE};  // (a length past the end)
    CHECK(trk_classify(LONG, sizeof LONG).kind == TRK_NONE);
    CHECK(trk_classify(NULL, 0).kind == TRK_NONE);
    CHECK(!strcmp(trk_name(TRK_AIRTAG), "AIRTAG") && !strcmp(trk_name(99), "?"));
}

int main(void)
{
    test_apple();
    test_others();
    test_broken();
    if (s_fail) {
        printf("test_trktag: %d FAILED\n", s_fail);
        return 1;
    }
    printf("test_trktag: OK\n");
    return 0;
}
