#pragma once
// BLE NET, THE WIRE FORMAT (version 1; the phone side follows the same text: docs/wire.md of the companion app). A pure
// module with no ESP-IDF: ble_net.c runs it, tests/unit/test_ble_net_wire.c tests it on the host.
// Each direction is one byte stream (the rx writes, the tx notifications), cut anywhere, made of frames:
//   [type u8][len u16 little endian][payload: len bytes]
// HELLO {version, flags} is the first frame each way; IP carries one IPv4 packet (at most 1280 bytes); BYE stops the
// relay; STATE {wifi_ip, the id of the open app} goes from the board to the phone; ACTIVE {1 or 0} from the phone to
// the board: the companion app is on the screen of the phone or not. Every type but IP has at most 255 bytes; an unknown
// one is skipped.
#include <stdbool.h>
#include <stdint.h>

enum {
    BNW_HELLO = 0,
    BNW_IP = 1,
    BNW_BYE = 2,
    BNW_STATE = 3,
    BNW_ACTIVE = 4,
};
#define BNW_VERSION  1
#define BNW_HDR      3     // the type and the length
#define BNW_MAX_IP   1280  // the longest IP frame (the MTU of the link)
#define BNW_MAX_CTRL 255   // the longest frame of each other type
// the room that an IP frame leaves free in the queue of the board: the control frames (HELLO, STATE, BYE) always fit
#define BNW_RESERVE 1024

// ---------------------------------------------------------------- the stream of the phone (rx)
typedef struct {
    // the HELLO of the phone (version 1): the link is up; again = a later HELLO (the phone started its relay again)
    void (*hello)(void *ctx, bool again);
    void (*ip)(void *ctx, const uint8_t *pkt, int n);  // an IP frame (only after the HELLO of the phone)
    void (*stop)(void *ctx,
                 bool bye);  // the relay stops: bye = the board answers BYE (an error), else the phone sent BYE
    void (*active)(void *ctx, bool on);  // ACTIVE (only after the HELLO of the phone)
    void *ctx;
} bnw_rx_ops_t;

typedef struct {
    bnw_rx_ops_t ops;
    uint8_t hdr[BNW_HDR];
    uint8_t hn;       // the bytes of the header so far
    uint16_t len;     // the length of the frame
    uint16_t got;     // the bytes of its payload so far
    bool peer_hello;  // the HELLO of the phone came
    bool stopped;     // BYE went one way or the other: the rest of the stream is not read
    uint8_t buf[BNW_MAX_IP];
} bnw_rx_t;

void bnw_rx_init(bnw_rx_t *r, const bnw_rx_ops_t *ops);
// the bytes of one write of the phone (a frame can end in a later write)
void bnw_rx_feed(bnw_rx_t *r, const uint8_t *d, int n);

// ---------------------------------------------------------------- the frames of the board (tx)
void bnw_hdr(uint8_t out[BNW_HDR], uint8_t type, uint16_t len);
// the payload of STATE (at most BNW_MAX_CTRL bytes; the id is cut at a whole UTF-8 character); its length
int bnw_state(uint8_t out[BNW_MAX_CTRL], bool wifi_ip, const char *app);

// THE QUEUE of the stream of the board: whole frames in a ring of bytes; the notifications take any cut of it. An IP
// frame that does not fit (with BNW_RESERVE left free) is not queued: the board drops whole IP frames, never a part.
typedef struct {
    uint8_t *buf;
    uint32_t cap;
    uint32_t head;  // the first byte to send
    uint32_t len;   // the bytes in the queue
} bnw_ring_t;

void bnw_ring_init(bnw_ring_t *r, uint8_t *buf, uint32_t cap);
void bnw_ring_clear(bnw_ring_t *r);
// A frame with a payload of len bytes: its header goes in now, then the payload with bnw_ring_put (exactly len
// bytes, in parts). false: no room, nothing went in (an IP frame leaves BNW_RESERVE bytes free; a control frame takes
// all the room).
bool bnw_ring_begin(bnw_ring_t *r, uint8_t type, uint16_t len);
void bnw_ring_put(bnw_ring_t *r, const void *d, uint32_t n);
// a whole frame from one buffer (bnw_ring_begin + bnw_ring_put)
bool bnw_ring_frame(bnw_ring_t *r, uint8_t type, const void *payload, uint16_t len);
// the bytes in one piece at the offset off from the first one (*p: where); 0 = none
uint32_t bnw_ring_seg(const bnw_ring_t *r, uint32_t off, const uint8_t **p);
void bnw_ring_drop(bnw_ring_t *r, uint32_t n);  // n bytes were sent
