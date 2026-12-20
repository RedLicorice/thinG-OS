// TFN OS SDK example: GATT ECHO, the own Bluetooth LE service of an app (tfn/gatt.h).
//
// A phone (or a computer) connects to the service of app.json "gatt" with no pairing ("open": true), subscribes to tx
// and writes to rx:
//   - bytes that do not start with '!': the board sends them back (a notification of tx);
//   - "!i": the board answers "mtu=<n> rssi=<dBm>";
//   - "!s<ms>": a stream as fast as the radio takes it, for <ms> ms; "!r<ms>,<bytes a second>": a stream at that
//     rate (MINERVA: 32000). Each packet has MTU - 3 bytes: a sequence number (4 bytes, little endian), then the
//     filler. At the end: "!end <packets> <bytes> <full>" (full: the calls that got TFN_GATT_E_BUSY).
// The screen shows the link: connected, the MTU, the signal, the reason when a phone cannot connect, the counters.
//
// What this example shows:
//   - the write callback runs on the task of the Bluetooth host: it only copies the bytes into a ring, the app task
//     answers in update();
//   - tfn_gatt_notify() returns TFN_GATT_E_BUSY when the buffers of the radio are full: the app tries again in the
//     next frame (no wait, no loss);
//   - the manufacturer data of the advertising (tfn_gatt_adv_data): a phone can tell the boards apart before it
//     connects.
//
// Build (from tfn-os/, with an SDK package of a DEV build of the am175: sdk/tools/sdk_pack.py):
//   python <sdk>/tools/tfn_app.py build sdk/examples/gattecho --kinds am175 --push <board ip> --open
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "tfn/app.h"
#include "tfn/gatt.h"
#include "tfn/gfx.h"
#include "tfn/input.h"
#include "tfn/kfont.h"
#include "tfn/uikit.h"

#define RING 8192  // the bytes of the writes that wait for the app task (a power of 2)

// the ring of the writes: the host task puts, the app task takes (one writer, one reader). Each write: 2 bytes of
// length, then the bytes.
static uint8_t s_ring[RING];
static volatile uint32_t s_put, s_take;
static volatile uint32_t s_writes, s_lost;

static uint32_t s_rx_bytes, s_tx_bytes, s_pkts, s_full, s_seq;
static int64_t s_stream_end;  // a stream runs until this time (0: none)
static int s_rate;            // its bytes a second (0: as fast as the radio takes them)
static int64_t s_stream_t0;
static char s_last[40];
static char s_end[48];  // the end of a stream that waits for room in the radio ("" = none)

static void ring_put(const uint8_t *d, int n)
{
    if (RING - (s_put - s_take) < (uint32_t)n + 2) {
        s_lost++;
        return;
    }
    uint32_t p = s_put;
    s_ring[p++ % RING] = (uint8_t)n;
    s_ring[p++ % RING] = (uint8_t)(n >> 8);
    for (int i = 0; i < n; i++) {
        s_ring[p++ % RING] = d[i];
    }
    s_put = p;  // (last: the reader sees a whole write)
}

static int ring_take(uint8_t *d, int max)
{
    if (s_take == s_put) {
        return -1;
    }
    uint32_t p = s_take;
    int n = s_ring[p++ % RING];
    n |= s_ring[p++ % RING] << 8;
    for (int i = 0; i < n; i++) {
        const uint8_t b = s_ring[p++ % RING];
        if (i < max) {
            d[i] = b;
        }
    }
    s_take = p;
    return n < max ? n : max;
}

// the task of the Bluetooth host: copy and go
static void on_write(const uint8_t *d, int n)
{
    s_writes++;
    ring_put(d, n);
}

static bool send_text(const char *t)
{
    if (tfn_gatt_notify((const uint8_t *)t, (int)strlen(t)) != 0) {
        return false;
    }
    s_tx_bytes += strlen(t);
    return true;
}

static void command(const uint8_t *d, int n, int64_t now)
{
    char t[48];
    s_rx_bytes += n;
    if (n < 1 || d[0] != '!') {
        if (tfn_gatt_notify(d, n) == 0) {  // (the echo)
            s_tx_bytes += n;
        }
        snprintf(s_last, sizeof s_last, "ECHO %d BYTES", n);
        return;
    }
    const int l = n < (int)sizeof t - 1 ? n : (int)sizeof t - 1;
    memcpy(t, d, l);
    t[l] = 0;
    if (t[1] == 'i') {
        snprintf(t, sizeof t, "mtu=%d rssi=%d", tfn_gatt_mtu(), tfn_gatt_rssi());
        send_text(t);
    } else if (t[1] == 's' || t[1] == 'r') {
        const char *c = strchr(t, ',');
        s_rate = t[1] == 'r' && c ? atoi(c + 1) : 0;
        s_stream_t0 = now;
        s_stream_end = now + atoi(t + 2);
        s_pkts = s_full = s_seq = 0;
        snprintf(s_last, sizeof s_last, "STREAM %d MS", atoi(t + 2));
    }
}

// the stream: packets of MTU - 3 bytes until the radio is full, or until the rate of now
static void stream(int64_t now)
{
    uint8_t b[512];
    const int size = tfn_gatt_mtu() - 3;
    if (size < 8 || size > (int)sizeof b) {
        return;
    }
    for (int i = 0; i < 64; i++) {
        if (s_rate && (int64_t)(s_seq + 1) * size * 1000 > (now - s_stream_t0) * (int64_t)s_rate) {
            return;  // (on time)
        }
        memset(b, 'A' + s_seq % 26, size);
        memcpy(b, &s_seq, 4);
        const int rc = tfn_gatt_notify(b, size);
        if (rc == TFN_GATT_E_BUSY) {
            s_full++;
            return;  // (the next frame)
        }
        if (rc != 0) {
            s_stream_end = 0;
            return;
        }
        s_seq++;
        s_pkts++;
        s_tx_bytes += size;
    }
}

static void enter(int64_t now)
{
    (void)now;
    static const uint8_t MFG[4] = {'E', 'C', 'H', 'O'};
    s_put = s_take = 0;
    s_stream_end = 0;
    s_last[0] = 0;
    s_end[0] = 0;
    tfn_gatt_on_write(on_write);
    tfn_gatt_adv_data(MFG, sizeof MFG);
}

static void leave(void)
{
    tfn_gatt_on_write(NULL);
}

static void input(const input_event_t *ev)
{
    (void)ev;  // (no keys: the phone drives the app)
}

static void update(int64_t now)
{
    uint8_t d[512];
    int n;
    while ((n = ring_take(d, sizeof d)) >= 0) {
        command(d, n, now);
    }
    if (s_stream_end && now < s_stream_end && tfn_gatt_connected()) {
        stream(now);
    } else if (s_stream_end) {
        snprintf(s_end, sizeof s_end, "!end %lu %lu %lu", (unsigned long)s_pkts,
                 (unsigned long)(s_pkts * (tfn_gatt_mtu() - 3)), (unsigned long)s_full);
        s_stream_end = 0;
    }
    if (s_end[0] && (send_text(s_end) || !tfn_gatt_connected())) {
        s_end[0] = 0;  // (sent, or nobody to send it to; else again in the next frame)
    }
}

static void render(int64_t now)
{
    (void)now;
    char b[48];
    gfx_fill(rgb(8, 12, 20));
    const bool on = tfn_gatt_connected();
    const char *busy = tfn_gatt_busy();
    ui_text_c(&KF_NAME, gfx_w / 2, 40, on ? "CONNECTED" : busy ? busy : "WAITING", on ? rgb(90, 220, 140) : rgb(240, 200, 90));
    snprintf(b, sizeof b, "MTU %d  RSSI %d", tfn_gatt_mtu(), tfn_gatt_rssi());
    ui_text_c(&KF_LABEL, gfx_w / 2, 80, b, rgb(200, 210, 230));
    snprintf(b, sizeof b, "IN %lu  OUT %lu", (unsigned long)s_rx_bytes, (unsigned long)s_tx_bytes);
    ui_text_c(&KF_LABEL, gfx_w / 2, 115, b, rgb(200, 210, 230));
    snprintf(b, sizeof b, "WRITES %lu  LOST %lu  FULL %lu", (unsigned long)s_writes, (unsigned long)s_lost,
             (unsigned long)s_full);
    ui_text_c(&KF_LABEL, gfx_w / 2, 150, b, rgb(150, 160, 180));
    ui_text_c(&KF_LABEL, gfx_w / 2, 185, s_last, rgb(150, 160, 180));
}

const app_t app_gattecho = {
    .name = "GATT ECHO",
    .landscape = true,
    .enter = enter,
    .leave = leave,
    .input = input,
    .update = update,
    .render = render,
    .round_fit = true,
};
