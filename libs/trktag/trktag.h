#pragma once
// TRKTAG: which item tracker sent a Bluetooth LE advertising packet (an AirTag, a Tile, a SmartTag, a tag of the
// Google network). The ORB RADAR tracker mode and the console command "ble adv" read the raw reports of
// tfn/ble_scan.h with it. One header with static functions: each user has its own copy, no ABI names.
//
// THE SIGNS (the public layouts; the ids of the Bluetooth SIG):
// - Apple Find My (offline finding): manufacturer data of the company 0x004C, Apple message 0x12. Its first byte is
//   the status: bits 4-5 = the kind of device (0 an Apple phone or computer, 1 AirTag, 2 an accessory of the Find My
//   network, 3 AirPods; the AirGuard filters). A payload of 25 bytes: the tag is away from its owner; 2 bytes: the
//   owner is near. The Apple phones and computers (kind 0) are not trackers here. The Apple message 0x07 is the
//   proximity pairing of the AirPods (furiousMAC continuity), not Find My: it is not a tracker either.
// - Tile: the 16-bit service 0xFEED (Tile, Inc.; also 0xFEEC), as a service UUID or service data.
// - Samsung SmartTag: the service data 0xFD5A (Samsung Electronics).
// - Google Find Hub network (FMDN): the service data 0xFEAA (Eddystone) with the frame type 0x40, or 0x41 while the
//   unwanted tracking protection is on (the tag is away from its owner). The other Eddystone frames (0x00 UID, 0x10
//   URL, 0x20 TLM) are plain beacons.
// - DULT (the IETF accessory protocol of Apple and Google for all networks): the service data 0xFCB2, then the network
//   id (1 byte), then the near-owner bit (bit 0).
// The order: Apple, DULT, Google, SmartTag, Tile (a tag of two networks gets the first one).
#include <stdbool.h>
#include <stdint.h>

enum {
    TRK_NONE,
    TRK_AIRTAG,    // Apple AirTag
    TRK_FINDMY,    // another accessory of the Apple Find My network (a Chipolo, a Pebblebee, ...)
    TRK_AIRPODS,   // AirPods that are away from their owner (they can track too)
    TRK_TILE,      // Tile
    TRK_SMARTTAG,  // Samsung SmartTag
    TRK_GOOGLE,    // a tag of the Google Find Hub network
    TRK_DULT,      // a tag of another network that speaks DULT
    TRK_KINDS
};

typedef struct {
    uint8_t kind;  // TRK_*
    bool near;     // the tag says that its owner is near (Apple 2-byte payload, the DULT bit)
    bool away;     // the tag says that it is away from its owner (Apple 25 bytes, Google 0x41, DULT bit 0)
} trk_tag_t;

// the short name of a kind, for a label on the screen
static inline const char *trk_name(int kind)
{
    static const char *const N[TRK_KINDS] = {"?", "AIRTAG", "FIND MY", "AIRPODS", "TILE", "SMARTTAG", "GOOGLE", "DULT"};
    return kind > 0 && kind < TRK_KINDS ? N[kind] : N[0];
}

static inline uint16_t trk_u16(const uint8_t *p)
{
    return (uint16_t)(p[0] | p[1] << 8);
}

// the Apple messages of a manufacturer data (after the company id): type, length, value, ...
static inline void trk_apple(const uint8_t *p, int n, trk_tag_t *t)
{
    while (n >= 2) {
        const int type = p[0], len = p[1];
        if (len + 2 > n) {
            return;
        }
        if (type == 0x12 && (len == 25 || len == 2)) {
            static const uint8_t KIND[4] = {TRK_NONE, TRK_AIRTAG, TRK_FINDMY, TRK_AIRPODS};
            t->kind = KIND[(p[2] >> 4) & 3];
            t->near = len == 2;
            t->away = len == 25;
            return;
        }
        p += 2 + len;
        n -= 2 + len;
    }
}

// The tracker of an advertising packet (d: the AD structures, n bytes). TRK_NONE when it is not a known tracker.
static inline trk_tag_t trk_classify(const uint8_t *d, int n)
{
    trk_tag_t t = {TRK_NONE, false, false};
    uint8_t best = 0;  // (the rank of the sign that won: Apple 5 .. Tile 1)
    trk_tag_t cand;
    for (int i = 0; i + 1 < n;) {
        const int len = d[i];
        if (len == 0 || i + 1 + len > n) {
            break;
        }
        const int type = d[i + 1];
        const uint8_t *v = &d[i + 2];
        const int vn = len - 1;
        uint8_t rank = 0;
        cand = (trk_tag_t){TRK_NONE, false, false};
        if (type == 0xFF && vn >= 2 && trk_u16(v) == 0x004C) {
            trk_apple(v + 2, vn - 2, &cand);
            rank = cand.kind ? 5 : 0;
        } else if (type == 0x16 && vn >= 2) {
            const uint16_t u = trk_u16(v);
            if (u == 0xFCB2 && vn >= 4) {
                cand.kind = TRK_DULT;
                cand.near = v[3] & 1;
                cand.away = !cand.near;
                rank = 4;
            } else if (u == 0xFEAA && vn >= 3 && (v[2] == 0x40 || v[2] == 0x41)) {
                cand.kind = TRK_GOOGLE;
                cand.away = v[2] == 0x41;
                rank = 3;
            } else if (u == 0xFD5A) {
                cand.kind = TRK_SMARTTAG;
                rank = 2;
            } else if (u == 0xFEED || u == 0xFEEC) {
                cand.kind = TRK_TILE;
                rank = 1;
            }
        } else if (type == 0x02 || type == 0x03) {  // (a list of 16-bit service UUIDs)
            for (int k = 0; k + 1 < vn; k += 2) {
                const uint16_t u = trk_u16(v + k);
                if ((u == 0xFEED || u == 0xFEEC) && rank < 1) {
                    cand.kind = TRK_TILE;
                    rank = 1;
                } else if (u == 0xFD5A && rank < 2) {
                    cand.kind = TRK_SMARTTAG;
                    rank = 2;
                }
            }
        }
        if (rank > best) {
            best = rank;
            t = cand;
        }
        i += 1 + len;
    }
    return t;
}
