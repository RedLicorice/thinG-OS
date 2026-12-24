// BLE NET, the wire format (see ble_net_wire.h). No ESP-IDF here: the host test builds this file as it is.
#include <string.h>
#include "ble_net_wire.h"

// ---------------------------------------------------------------- rx
void bnw_rx_init(bnw_rx_t *r, const bnw_rx_ops_t *ops)
{
    r->ops = *ops;
    r->hn = 0;
    r->len = r->got = 0;
    r->peer_hello = false;
    r->stopped = false;
}

static void stop(bnw_rx_t *r, bool bye)
{
    r->stopped = true;
    r->ops.stop(r->ops.ctx, bye);
}

// one whole frame (r->hdr, r->buf)
static void frame(bnw_rx_t *r)
{
    const uint8_t t = r->hdr[0];
    switch (t) {
    case BNW_HELLO:
        if (r->len < 2 || r->buf[0] != BNW_VERSION) {
            stop(r, true);  // (a HELLO that does not parse, or another version: BYE)
            return;
        }
        r->ops.hello(r->ops.ctx, r->peer_hello);
        r->peer_hello = true;
        return;
    case BNW_IP:
        if (r->peer_hello) {
            r->ops.ip(r->ops.ctx, r->buf, r->len);
        }
        return;
    case BNW_ACTIVE:
        if (r->peer_hello && r->len) {
            r->ops.active(r->ops.ctx, r->buf[0] != 0);
        }
        return;
    case BNW_BYE:
        stop(r, false);  // (the receiver of BYE stops with no answer)
        return;
    default:
        return;  // (STATE goes only to the phone; an unknown type is skipped)
    }
}

void bnw_rx_feed(bnw_rx_t *r, const uint8_t *d, int n)
{
    while (!r->stopped) {
        if (r->hn < BNW_HDR) {
            if (n <= 0) {
                return;
            }
            r->hdr[r->hn++] = *d++;
            n--;
            if (r->hn < BNW_HDR) {
                continue;
            }
            r->len = (uint16_t)(r->hdr[1] | r->hdr[2] << 8);
            r->got = 0;
            if (r->len > (r->hdr[0] == BNW_IP ? BNW_MAX_IP : BNW_MAX_CTRL)) {
                stop(r, true);  // (a frame longer than its type allows: the stream cannot be read any more)
                return;
            }
        }
        const int k = r->len - r->got < n ? r->len - r->got : n;
        if (k > 0) {
            memcpy(r->buf + r->got, d, (size_t)k);
            r->got += (uint16_t)k;
            d += k;
            n -= k;
        }
        if (r->got < r->len) {
            return;  // (the rest comes in a later write)
        }
        r->hn = 0;
        frame(r);
    }
}

// ---------------------------------------------------------------- tx
void bnw_hdr(uint8_t out[BNW_HDR], uint8_t type, uint16_t len)
{
    out[0] = type;
    out[1] = (uint8_t)len;
    out[2] = (uint8_t)(len >> 8);
}

int bnw_state(uint8_t out[BNW_MAX_CTRL], bool wifi_ip, const char *app)
{
    out[0] = wifi_ip ? 1 : 0;
    int n = app ? (int)strlen(app) : 0;
    if (n > BNW_MAX_CTRL - 1) {
        n = BNW_MAX_CTRL - 1;
        while (n > 0 && ((uint8_t)app[n] & 0xC0) == 0x80) {
            n--;  // (the cut goes before a continuation byte: a whole character)
        }
    }
    if (n) {
        memcpy(out + 1, app, (size_t)n);
    }
    return 1 + n;
}

void bnw_ring_init(bnw_ring_t *r, uint8_t *buf, uint32_t cap)
{
    r->buf = buf;
    r->cap = cap;
    bnw_ring_clear(r);
}

void bnw_ring_clear(bnw_ring_t *r)
{
    r->head = 0;
    r->len = 0;
}

void bnw_ring_put(bnw_ring_t *r, const void *d, uint32_t n)
{
    const uint8_t *s = d;
    while (n) {
        const uint32_t at = (r->head + r->len) % r->cap;
        const uint32_t k = r->cap - at < n ? r->cap - at : n;
        memcpy(r->buf + at, s, k);
        r->len += k;
        s += k;
        n -= k;
    }
}

bool bnw_ring_begin(bnw_ring_t *r, uint8_t type, uint16_t len)
{
    const uint32_t need = BNW_HDR + (uint32_t)len + (type == BNW_IP ? BNW_RESERVE : 0);
    if (r->cap - r->len < need) {
        return false;
    }
    uint8_t h[BNW_HDR];
    bnw_hdr(h, type, len);
    bnw_ring_put(r, h, sizeof h);
    return true;
}

bool bnw_ring_frame(bnw_ring_t *r, uint8_t type, const void *payload, uint16_t len)
{
    if (!bnw_ring_begin(r, type, len)) {
        return false;
    }
    bnw_ring_put(r, payload, len);
    return true;
}

uint32_t bnw_ring_seg(const bnw_ring_t *r, uint32_t off, const uint8_t **p)
{
    if (off >= r->len) {
        return 0;
    }
    const uint32_t at = (r->head + off) % r->cap;
    const uint32_t k = r->cap - at;
    *p = r->buf + at;
    return k < r->len - off ? k : r->len - off;
}

void bnw_ring_drop(bnw_ring_t *r, uint32_t n)
{
    if (n > r->len) {
        n = r->len;
    }
    r->head = (r->head + n) % r->cap;
    r->len -= n;
}
