// The format change of audio.c for a codec that runs at two times the rate of the mix, in slots of 32 bits
// (BOARD_CODEC_2X): 24 kHz, 16 bits to 48 kHz, 32 bits for the speaker, and back for the microphones. The filter is the
// half-band filter of 7 taps (-1 0 9 16 9 0 -1) / 32: flat to about 8 kHz, and cheap.
#pragma once
#include <stdint.h>
#include <string.h>

static inline int16_t rate2x_mid(int a, int b, int c, int d)
{
    const int v = (9 * (b + c) - (a + d) + 8) >> 4;
    return (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
}

// Speaker: n stereo frames of `in` to 2 * n frames of `out`. h: the last 3 frames of the call before (start: zeros).
static inline void rate2x_up(int16_t h[6], const int16_t *in, int32_t *out, int n)
{
    for (int i = 0; i < n; i++, in += 2, out += 4) {
        for (int c = 0; c < 2; c++) {
            out[c] = h[2 + c] * 65536;
            out[2 + c] = rate2x_mid(h[c], h[2 + c], h[4 + c], in[c]) * 65536;
        }
        memmove(h, h + 2, 4 * sizeof *h);
        h[4] = in[0];
        h[5] = in[1];
    }
}

// Microphones: 2 * n stereo frames of `in` to n frames of `out`. h: the last 6 frames of the call before (start:
// zeros).
static inline void rate2x_down(int16_t h[12], const int32_t *in, int16_t *out, int n)
{
    for (int i = 0; i < n; i++, in += 4, out += 2) {
        const int16_t s[4] = {(int16_t)(in[0] >> 16), (int16_t)(in[1] >> 16), (int16_t)(in[2] >> 16),
                              (int16_t)(in[3] >> 16)};
        for (int c = 0; c < 2; c++) {
            // the 7 samples: the 6 of h and the first new one; the middle one is the 4th
            out[c] = (int16_t)((h[6 + c] + rate2x_mid(h[c], h[4 + c], h[8 + c], s[c])) >> 1);
        }
        memmove(h, h + 4, 8 * sizeof *h);
        memcpy(h + 8, s, sizeof s);
    }
}
