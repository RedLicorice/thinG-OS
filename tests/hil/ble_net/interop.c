// Interop: the firmware's wire codec (main/ble_net_wire.c) against the Go relay core (relayhelper.bin) over pipes.
// The "board" sends HELLO + STATE in 244-byte notifications (version given on the command line), reads the phone's
// stream and reports what it decoded. Usage: interop <helper> <version>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>
#include <poll.h>
#include "ble_net_wire.h"

static int s_hello, s_ip, s_stop = -1, s_syn;
static void on_hello(void *c, bool again)
{
    (void)c;
    (void)again;
    s_hello++;
}
static void on_ip(void *c, const uint8_t *p, int n)
{
    (void)c;
    s_ip++;
    // IPv4, TCP, to 10.77.0.2 port 80, SYN
    if (n >= 40 && (p[0] >> 4) == 4 && p[9] == 6 && p[16] == 10 && p[17] == 77 && p[18] == 0 && p[19] == 2 &&
        p[22] == 0 && p[23] == 80 && (p[33] & 0x02)) {
        s_syn++;
    }
}
static void on_stop(void *c, bool bye)
{
    (void)c;
    s_stop = bye;
}

int main(int argc, char **argv)
{
    int to[2], from[2];
    pipe(to);
    pipe(from);
    pid_t pid = fork();
    if (!pid) {
        dup2(to[0], 0);
        dup2(from[1], 1);
        execl(argv[1], argv[1], (char *)NULL);
        _exit(1);
    }
    static uint8_t qb[16384];
    bnw_ring_t q;
    bnw_ring_init(&q, qb, sizeof qb);
    const uint8_t hello[2] = {(uint8_t)atoi(argv[2]), 0};
    bnw_ring_frame(&q, BNW_HELLO, hello, 2);
    uint8_t st[BNW_MAX_CTRL];
    const int sn = bnw_state(st, false, "MINERVA");
    bnw_ring_frame(&q, BNW_STATE, st, (uint16_t)sn);
    while (q.len) {  // notifications of at most 244 bytes (here a few bytes each, to cut the frames)
        uint8_t note[2 + 7];
        const uint8_t *p;
        uint32_t n = bnw_ring_seg(&q, 0, &p);
        n = n > 7 ? 7 : n;
        note[0] = (uint8_t)n;
        note[1] = 0;
        memcpy(note + 2, p, n);
        write(to[1], note, 2 + n);
        bnw_ring_drop(&q, n);
    }
    bnw_rx_t rx;
    const bnw_rx_ops_t ops = {.hello = on_hello, .ip = on_ip, .stop = on_stop};
    bnw_rx_init(&rx, &ops);
    struct pollfd pf = {.fd = from[0], .events = POLLIN};
    while (poll(&pf, 1, 4000) > 0) {  // (the helper dials in 1 s after STATE)
        uint8_t h[2], b[65536];
        if (read(from[0], h, 2) != 2) {
            break;
        }
        const int n = h[0] | h[1] << 8;
        int got = 0;
        while (got < n) {
            const int k = (int)read(from[0], b + got, (size_t)(n - got));
            if (k <= 0) {
                break;
            }
            got += k;
        }
        bnw_rx_feed(&rx, b, got);
        if (s_syn || s_stop >= 0) {
            break;
        }
    }
    close(to[1]);
    kill(pid, 9);
    waitpid(pid, NULL, 0);
    printf("INTEROP v%s: phone HELLO %d, IP frames %d (dial-in SYN to 10.77.0.2:80: %d), stop %s\n", argv[2], s_hello,
           s_ip, s_syn, s_stop < 0 ? "none" : s_stop ? "BYE to send" : "BYE received");
    return 0;
}
