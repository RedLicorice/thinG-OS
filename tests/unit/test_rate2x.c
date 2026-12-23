// The unit test of the rate change of the ES8389 board (main/rate2x.h): a tone goes from 24 kHz to 48 kHz and back in
// blocks, as in main/audio.c, and it stays the same tone (its level, its delay of 3.5 frames, its two channels).
// Build and run: python tests/unit/run.py
#include "rate2x.h"
#include <math.h>
#include <stdio.h>

#define N     2400
#define BLOCK 120
#define DELAY 3.5  // frames of 24 kHz through both filters

static int s_fail;
#define CHECK(c)                                                                                                       \
    do {                                                                                                               \
        if (!(c)) {                                                                                                    \
            printf("FAIL line %d: %s\n", __LINE__, #c);                                                                \
            s_fail++;                                                                                                  \
        }                                                                                                              \
    } while (0)

static int16_t s_in[2 * N], s_back[2 * N];
static int32_t s_up[4 * N];

static void there_and_back(void)
{
    int16_t hu[6] = {0}, hd[12] = {0};
    for (int i = 0; i < N; i += BLOCK) {
        rate2x_up(hu, s_in + 2 * i, s_up + 4 * i, BLOCK);
        rate2x_down(hd, s_up + 4 * i, s_back + 2 * i, BLOCK);
    }
}

// the sample of the test tone at the frame t: 1 kHz left, 3 kHz right
static double tone(int ch, double t)
{
    return (ch ? 9000 : 12000) * sin(t * 2 * M_PI * (ch ? 3000 : 1000) / 24000);
}

int main(void)
{
    there_and_back();  // silence stays silence
    for (int i = 0; i < 2 * N; i++) {
        CHECK(s_back[i] == 0);
    }

    for (int i = 0; i < 2 * N; i++) {
        s_in[i] = (int16_t)tone(i & 1, i / 2);
    }
    there_and_back();
    double worst = 0;
    for (int i = 2 * 50; i < 2 * N; i++) {
        worst = fmax(worst, fabs(s_back[i] - tone(i & 1, i / 2 - DELAY)));
    }
    printf("rate2x: the largest difference %.0f\n", worst);
    CHECK(worst < 100);

    for (int i = 0; i < 2 * N; i++) {  // full scale: no overflow (a wrap would change the sign)
        s_in[i] = i / 2 % 48 < 24 ? 32767 : -32768;
    }
    there_and_back();
    CHECK(s_back[2 * (48 * 20 + 12)] > 30000 && s_back[2 * (48 * 20 + 36)] < -30000);
    printf(s_fail ? "RATE2X: %d FAULTS\n" : "RATE2X OK\n", s_fail);
    return s_fail != 0;
}
