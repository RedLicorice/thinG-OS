// The unit test of the world of ORB RADAR (apps_gos/orbradar/orb_trk.c): the walk (steps, turns, the yaw of the gyro on a
// tilted board, the bias of the yaw), the path points, the fit of the place of a tracker from a walk with noisy
// signals (whole, and as a job of a few rows in each frame), the ring while the walk is a straight line, the end of a
// tracker that is not heard, the layers (their models, their ranks in a full world, the forget of a layer) and the
// order of the sources on the screen (the rank, the distance, the cap, the sources that must show).
// THE BOUND: a walk round a square of 4.2 m (6 steps, a turn right, 6, a turn right, 6, a turn right, 5), signals
// with 4 dB of Gaussian noise (5 packets at each step), the true P0 (-55 .. -67 dBm) unknown to the fit, 100 trackers
// 1-7 m from the middle of the square, all sides: at least 75 get a place (the rest stay rings: the fit says it does
// not know), and of those the error is under 1.0 m on average and under 2.0 m for 90 %. With no noise each place is
// within 1 m. With the wrong path loss exponent (2.7 true, 2.2 in the fit): under 1.5 m on average.
// Build and run: python tests/unit/run.py
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../apps_gos/orbradar/orb_trk.h"

static int s_fail;
#define CHECK(c)                                                                                                       \
    do {                                                                                                               \
        if (!(c)) {                                                                                                    \
            printf("FAIL line %d: %s\n", __LINE__, #c);                                                                \
            s_fail++;                                                                                                  \
        }                                                                                                              \
    } while (0)

static ot_world_t s_w;
static uint32_t s_seed = 12345;

static float rnd(void)
{
    s_seed = s_seed * 1664525u + 1013904223u;
    return ((s_seed >> 8) + 0.5f) / 16777216.0f;
}
static float gauss(void)
{
    return sqrtf(-2 * logf(rnd())) * cosf(6.2831853f * rnd());
}

static const uint8_t ADDR[6] = {1, 2, 3, 4, 5, 6};

// the reports of a tracker at (tx, ty) with the path loss p0, n at the place of the user now
static void hear(float tx, float ty, float p0, float n, float noise, int packets, int64_t *t)
{
    for (int k = 0; k < packets; k++) {
        const float d = fmaxf(hypotf(tx - s_w.x, ty - s_w.y), 0.3f);
        float r = p0 - 10 * n * log10f(d) + noise * gauss();
        r = fminf(fmaxf(r, -105), -25);
        ot_heard(&s_w, 0, ADDR, (int8_t)lrintf(r), *t);
        *t += 400;
    }
}

// the walk round the square; the error of the fit (m), or -1 for a ring
static float walk_fit(float tx, float ty, float p0, float n, float noise)
{
    int64_t t = 1000;
    ot_reset(&s_w, 0.7f);
    static const int LEG[4] = {6, 6, 6, 5};
    for (int leg = 0; leg < 4; leg++) {
        for (int s = 0; s < LEG[leg]; s++) {
            hear(tx, ty, p0, n, noise, 5, &t);
            ot_step(&s_w, 1);
        }
        ot_turn(&s_w, 1.5707963f);
    }
    hear(tx, ty, p0, n, noise, 5, &t);
    ot_fit(&s_w, 0);
    ot_tick(&s_w, t);
    const ot_tag_t *g = &s_w.t[0];
    return g->fix ? hypotf(g->fx - tx, g->fy - ty) : -1;
}

static void test_walk(void)
{
    ot_reset(&s_w, 0.7f);
    ot_step(&s_w, 6);
    CHECK(fabsf(s_w.x) < 1e-4f && fabsf(s_w.y - 4.2f) < 1e-4f);
    ot_turn(&s_w, 1.5707963f);  // (to the right)
    ot_step(&s_w, 6);
    CHECK(fabsf(s_w.x - 4.2f) < 1e-3f && fabsf(s_w.y - 4.2f) < 1e-3f);
    ot_turn(&s_w, 3 * 6.2831853f);  // (whole turns: the same heading, kept in -pi .. pi)
    CHECK(fabsf(s_w.head - 1.5707963f) < 1e-3f);
    // the yaw: a board tilted 40 degrees toward the user turns 0.5 rad about the vertical; the gyro sees the turn on
    // its y and z axes; the yaw is the full 0.5
    const float a = 0.6981317f, g[3] = {0, sinf(a), cosf(a)};
    const float dg[3] = {0, 0.5f * sinf(a), 0.5f * cosf(a)};
    CHECK(fabsf(ot_yaw(dg, g) - 0.5f) < 1e-4f);
    const float roll[3] = {0, cosf(a), -sinf(a)};  // (a turn about an axis at a right angle to gravity: no yaw)
    CHECK(fabsf(ot_yaw(roll, g)) < 1e-4f);
    const float none[3] = {0, 0, 0};
    CHECK(ot_yaw(dg, none) == 0);
    CHECK(fabsf(ot_dist(-60 - 22, -60, 2.2f) - 10) < 0.01f);
    // the bias of the yaw: 0.04 rad/s while still for 6 s (40 ms frames) is learned; then a real turn of 90 degrees
    // in 1 s (not still) comes whole, and the still time after it does not turn the heading
    ot_bias_t b = {0};
    float h = 0;
    for (int i = 0; i < 150; i++) {
        h += ot_unbias(&b, 0.04f * 0.04f, 0.04f, true);
    }
    CHECK(fabsf(b.rate - 0.04f) < 0.004f && fabsf(h) < 0.2f);
    h = 0;
    for (int i = 0; i < 25; i++) {
        h += ot_unbias(&b, (1.5707963f + 0.04f) * 0.04f, 0.04f, false);
    }
    for (int i = 0; i < 250; i++) {
        h += ot_unbias(&b, 0.04f * 0.04f, 0.04f, true);
    }
    CHECK(fabsf(h - 1.5707963f) < 0.05f);
    // a slow real turn while the caller says still (faster than the gate): not learned as bias
    ot_bias_t c = {0};
    for (int i = 0; i < 100; i++) {
        ot_unbias(&c, 0.3f * 0.04f, 0.04f, true);
    }
    CHECK(fabsf(c.rate) < 1e-6f);
}

static int cmp_f(const void *a, const void *b)
{
    const float x = *(const float *)a, y = *(const float *)b;
    return x < y ? -1 : x > y;
}

// 100 trackers round the square: the number with a place, their mean error and the error of 90 % of them
static int trials(float n, float noise, float *mean, float *p90, float *worst)
{
    static float err[100];
    int fixed = 0;
    float sum = 0;
    for (int k = 0; k < 100; k++) {
        const float ang = rnd() * 6.2831853f, r = 1 + 6 * rnd();
        const float tx = 2.1f + r * sinf(ang), ty = 2.1f + r * cosf(ang);
        const float e = walk_fit(tx, ty, -55 - 12 * rnd(), n, noise);
        if (e >= 0) {
            err[fixed++] = e;
            sum += e;
        }
    }
    qsort(err, (size_t)fixed, sizeof err[0], cmp_f);
    *mean = fixed ? sum / fixed : 99;
    *p90 = fixed ? err[fixed * 9 / 10] : 99;
    *worst = fixed ? err[fixed - 1] : 99;
    return fixed;
}

static void test_fit(void)
{
    float mean, p90, worst;
    int fixed = trials(2.2f, 4.0f, &mean, &p90, &worst);
    printf("test_orb_trk: 4 dB noise: %d of 100 placed, error mean %.2f m, 90 %% %.2f m, worst %.2f m\n", fixed,
           (double)mean, (double)p90, (double)worst);
    CHECK(fixed >= 75 && mean < 1.0f && p90 < 2.0f);
    fixed = trials(2.2f, 0, &mean, &p90, &worst);
    CHECK(fixed >= 90 && worst < 1.0f);
    fixed = trials(2.7f, 4.0f, &mean, &p90, &worst);
    printf("test_orb_trk: exponent 2.7: %d of 100 placed, error mean %.2f m, 90 %% %.2f m\n", fixed, (double)mean,
           (double)p90);
    CHECK(fixed >= 75 && mean < 1.5f);
}

static void test_ring(void)
{
    // a straight walk: the side of the line is not known, the tracker is a ring at its distance
    int64_t t = 1000;
    ot_reset(&s_w, 0.7f);
    for (int s = 0; s < 10; s++) {
        hear(4, 3, -60, 2.2f, 1.0f, 3, &t);
        ot_step(&s_w, 1);
    }
    CHECK(s_w.t[0].dirty);
    CHECK(ot_fit_next(&s_w, 12));
    CHECK(!s_w.t[0].fix && !s_w.t[0].dirty && !s_w.job.on);  // (a straight walk: no job)
    CHECK(!ot_fit_next(&s_w, 12));                           // (nothing new: no fit)
    ot_tick(&s_w, t);
    const float d = hypotf(4 - s_w.x, 3 - s_w.y);
    CHECK(fabsf(s_w.t[0].dist - d) < 0.35f * d + 0.5f);
    // standing still: one path point, more signals in it (at most OT_SAMP kept)
    const int npt = s_w.t[0].npt;
    hear(4, 3, -60, 2.2f, 1.0f, 20, &t);
    CHECK(s_w.t[0].npt == npt + 1 && s_w.t[0].pt[s_w.t[0].head].n == OT_SAMP);
    // a tracker not heard for a minute goes
    ot_tick(&s_w, t + OT_DROP + 1);
    CHECK(s_w.n == 0);
}

static void test_job(void)
{
    // the fit as a job of 12 rows in each frame gives the same place as the whole fit at once; a tracker that goes
    // while its job runs gets nothing (and nothing breaks)
    walk_fit(3, 5, -60, 2.2f, 3.0f);
    const ot_tag_t a = s_w.t[0];
    s_w.t[0].dirty = true;
    s_w.t[0].fix = false;
    int calls = 0;
    while (ot_fit_next(&s_w, 12)) {
        calls++;
    }
    CHECK(calls == 6);  // (61 rows: 5 calls of 12, then 1)
    CHECK(s_w.t[0].fix && s_w.t[0].fx == a.fx && s_w.t[0].fy == a.fy && s_w.t[0].doubt == a.doubt);
    s_w.t[0].dirty = true;
    CHECK(ot_fit_next(&s_w, 12) && s_w.job.on);
    ot_tick(&s_w, s_w.t[0].last_ms + OT_DROP + 1);
    CHECK(s_w.n == 0);
    while (ot_fit_next(&s_w, 12)) {
    }
    CHECK(!s_w.job.on);
}

static void test_many(void)
{
    // a rotating address is a new source; when the world is full the one heard the longest ago goes
    ot_reset(&s_w, 0.7f);
    uint8_t a[6] = {9, 9, 9, 9, 9, 0};
    for (int k = 0; k < OT_MAX + 3; k++) {
        a[5] = (uint8_t)k;
        CHECK(ot_heard(&s_w, 0, a, -70, 1000 + k) >= 0);
    }
    CHECK(s_w.n == OT_MAX);
    for (int i = 0; i < s_w.n; i++) {
        CHECK(s_w.t[i].addr[5] >= 3);
    }
}

static void test_layers(void)
{
    // the layers: one address in two layers is two sources; each layer has its own path loss; a full world of a high
    // rank refuses a source of a lower rank, and a source of a higher rank takes the place of the oldest lower one
    ot_reset(&s_w, 0.7f);
    s_w.m[1] = (ot_model_t){-40.0f, -55.0f, -25.0f, 2.7f, 1};  // (a WiFi access point: louder, a higher rank)
    const uint8_t a[6] = {7, 7, 7, 7, 7, 7};
    const int i0 = ot_heard(&s_w, 0, a, -62, 1000), i1 = ot_heard(&s_w, 1, a, -62, 1000);
    CHECK(i0 == 0 && i1 == 1 && s_w.n == 2 && ot_find(&s_w, 1, a) == 1 && ot_find(&s_w, 2, a) < 0);
    CHECK(ot_heard(&s_w, OT_LAYERS, a, -62, 1000) < 0);
    ot_tick(&s_w, 1000);
    CHECK(fabsf(s_w.t[0].dist - ot_dist(-62, -60, 2.2f)) < 1e-3f && s_w.t[1].dist > s_w.t[0].dist * 4);
    ot_forget(&s_w, 0);
    CHECK(s_w.n == 1 && s_w.t[0].layer == 1);
    uint8_t b[6] = {5, 5, 5, 5, 5, 0};
    for (int k = 1; s_w.n < OT_MAX; k++) {
        b[5] = (uint8_t)k;
        ot_heard(&s_w, 1, b, -50, 2000 + k);
    }
    CHECK(ot_heard(&s_w, 0, a, -50, 9000) < 0);  // (all of rank 1: no place for rank 0)
    s_w.m[2] = (ot_model_t){-60.0f, -78.0f, -45.0f, 2.2f, 3};
    CHECK(ot_heard(&s_w, 2, a, -50, 9000) == 0);  // (the oldest of rank 1 goes: the one heard at 1000)
    CHECK(s_w.n == OT_MAX && s_w.t[0].layer == 2);
}

static void test_order(void)
{
    // the order: by rank, then the nearest; the cap; a tracker away from its owner and the chosen one always show
    ot_reset(&s_w, 0.7f);
    s_w.m[0].rank = 3;  // (trackers)
    s_w.m[3].rank = 0;  // (BLE)
    uint8_t a[6] = {1, 1, 1, 1, 1, 0};
    for (int k = 0; k < 10; k++) {
        a[5] = (uint8_t)k;
        ot_heard(&s_w, 3, a, (int8_t)(-50 - k), 1000);  // (BLE: k = 0 is the nearest)
    }
    a[5] = 100;
    ot_heard(&s_w, 0, a, -80, 1000);  // (a far tracker)
    a[5] = 101;
    s_w.t[ot_heard(&s_w, 0, a, -90, 1000)].away = true;  // (a farther one, away from its owner)
    ot_tick(&s_w, 1000);
    int out[OT_MAX], rest;
    int n = ot_order(&s_w, 0xF, true, 4, -1, out, &rest);
    CHECK(n == 4 && rest == 8);
    CHECK(s_w.t[out[0]].addr[5] == 100 && s_w.t[out[1]].addr[5] == 101);  // (trackers first, the nearest first)
    CHECK(s_w.t[out[2]].addr[5] == 0 && s_w.t[out[3]].addr[5] == 1);
    n = ot_order(&s_w, 0xF, true, 1, 9, out, &rest);  // (cap 1: the away tracker and the chosen BLE source show too)
    CHECK(n == 3 && rest == 9 && out[1] == 11 && out[2] == 9);
    n = ot_order(&s_w, 1u << 3, false, OT_MAX, -1, out, &rest);  // (one layer, the nearest first, no cap)
    CHECK(n == 10 && rest == 0 && s_w.t[out[0]].addr[5] == 0 && s_w.t[out[9]].addr[5] == 9);
    n = ot_order(&s_w, 0x1, false, OT_MAX, -1, out, &rest);
    CHECK(n == 2 && s_w.t[out[0]].addr[5] == 100);
}

int main(void)
{
    test_walk();
    test_fit();
    test_ring();
    test_job();
    test_many();
    test_layers();
    test_order();
    if (s_fail) {
        printf("test_orb_trk: %d FAILED\n", s_fail);
        return 1;
    }
    printf("test_orb_trk: OK\n");
    return 0;
}
