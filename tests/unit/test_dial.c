// The unit test of the dial gestures (main/dial_core.c): made traces of the IMU at 200 Hz (twists, knocks, finger
// taps on the glass, walking, hand tremor, a still board) and the traces that a board recorded (the console
// "imu trace", tests/unit/vectors/dial_*.csv: each file name tells what it must give).
// Build and run: python tests/unit/run.py
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "dial_core.h"

#define HZ     200
#define DT_US  (1000000 / HZ)
#define PI_F   3.14159265f
#define DEG2RD 0.01745329f

static int s_fail;
#define CHECK(c, ...)                                                                                                  \
    do {                                                                                                               \
        if (!(c)) {                                                                                                    \
            s_fail++;                                                                                                  \
            printf("FAIL line %d: ", __LINE__);                                                                        \
            printf(__VA_ARGS__);                                                                                       \
            printf("\n");                                                                                              \
        }                                                                                                              \
    } while (0)

// a small fixed random (the same trace on each run)
static uint32_t s_rng = 12345;
static float rnd(void)
{
    s_rng = s_rng * 1664525u + 1013904223u;
    return (float)(s_rng >> 8) / 16777216.0f * 2.0f - 1.0f;
}

// one trace: the samples, the touches, and the counts of what the dial told
typedef struct {
    dial_core_t d;
    int64_t t;
    int steps, plus, minus, knocks, doubles, refused, why;
    int64_t knock_at;  // the time that the last knock was told
} run_t;

static void run_init(run_t *r, int sens)
{
    memset(r, 0, sizeof *r);
    dial_core_init(&r->d, sens);
    r->t = 1000000;
}

static void feed(run_t *r, const float a[3], const float w[3])
{
    dial_out_t o;
    r->t += DT_US;
    dial_core_feed(&r->d, r->t, a, w, &o);
    r->steps += o.steps;
    r->plus += o.steps > 0 ? o.steps : 0;
    r->minus += o.steps < 0 ? -o.steps : 0;
    r->knocks += o.knocks;
    r->doubles += o.doubles;
    r->refused += o.refused;
    if (o.refused) {
        r->why = o.why;
    }
    if (o.knocks || o.doubles) {
        r->knock_at = r->t;
    }
}

// the board in a hand (or on a desk: hand = 0): gravity on z, the noise of the sensor and of the hand
typedef struct {
    float hand;    // 0 = a desk, 1 = a hand
    float rate_z;  // the twist now (deg/s, + = clockwise)
    float bump;    // the high-pass bump of a knock now (g)
} scene_t;

static void sample(const scene_t *s, float a[3], float w[3])
{
    const float an = 0.003f + 0.006f * s->hand, wn = 0.004f + 0.03f * s->hand;
    a[0] = an * rnd() + s->bump * 0.6f;
    a[1] = an * rnd() + s->bump * 0.3f;
    a[2] = 1.0f + an * rnd() + s->bump * 0.74f;
    w[0] = wn * rnd();
    w[1] = wn * rnd() + 0.01f;  // (a small bias)
    w[2] = wn * rnd() - s->rate_z * DEG2RD;  // (-w[2] is clockwise)
}

static void idle(run_t *r, float hand, int ms)
{
    scene_t s = {hand, 0, 0};
    float a[3], w[3];
    for (int i = 0; i < ms * HZ / 1000; i++) {
        sample(&s, a, w);
        feed(r, a, w);
    }
}

// a twist of deg degrees (+ = clockwise) at peak deg/s: a smooth bell of speed
static void twist(run_t *r, float deg, float peak)
{
    const float dur = fabsf(deg) / peak * 2.0f;  // (the mean of the bell is half its peak)
    const int n = (int)(dur * HZ);
    scene_t s = {1, 0, 0};
    float a[3], w[3];
    for (int i = 0; i < n; i++) {
        const float u = (i + 0.5f) / n;
        s.rate_z = (deg > 0 ? peak : -peak) * 0.5f * (1.0f - cosf(2 * PI_F * u));
        sample(&s, a, w);
        feed(r, a, w);
    }
}

// a knock: a short impulse through the 6 Hz filter of the sensor (a bump of about 80 ms). touch_ms >= 0: a finger
// touches the glass that much after the bump starts (a finger tap: the bump is the finger)
static void knock(run_t *r, float g, float hand, int touch_ms)
{
    scene_t s = {hand, 0, 0};
    float a[3], w[3];
    const float tau = 0.015f;
    for (int i = 0; i < 40; i++) {
        const float t = (float)i / HZ;
        s.bump = g * (t / tau) * expf(1.0f - t / tau);
        if (touch_ms >= 0 && i * 1000 / HZ == touch_ms) {
            dial_core_touch(&r->d, r->t, true);
        }
        if (touch_ms >= 0 && i * 1000 / HZ == touch_ms + 90) {
            dial_core_touch(&r->d, r->t, false);
        }
        sample(&s, a, w);
        feed(r, a, w);
    }
}

// walking with the board in a hand: the steps (1.8 a second) shake it, the arm swings it
static void walk(run_t *r, int ms)
{
    float a[3], w[3];
    for (int i = 0; i < ms * HZ / 1000; i++) {
        const float t = (float)i / HZ, ph = fmodf(t * 1.8f, 1.0f);
        scene_t s = {1, 0, 0};
        sample(&s, a, w);
        a[2] += 0.25f * sinf(2 * PI_F * 1.8f * t) + (ph < 0.06f ? 0.5f * sinf(PI_F * ph / 0.06f) : 0) + 0.03f * rnd();
        a[0] += 0.12f * sinf(2 * PI_F * 0.9f * t);
        w[0] += 0.5f * sinf(2 * PI_F * 0.9f * t);
        w[1] += 0.3f * cosf(2 * PI_F * 0.9f * t);
        w[2] += 0.15f * sinf(2 * PI_F * 0.9f * t + 1.0f);
        feed(r, a, w);
    }
}

static void test_still(void)
{
    run_t r;
    run_init(&r, DIAL_HIGH);
    idle(&r, 0, 60000);
    CHECK(r.steps == 0 && r.knocks == 0 && r.doubles == 0 && r.refused == 0, "desk: %d steps %d knocks %d refused",
          r.plus + r.minus, r.knocks, r.refused);
    run_init(&r, DIAL_HIGH);
    idle(&r, 1, 60000);
    CHECK(r.plus + r.minus == 0 && r.knocks == 0 && r.doubles == 0, "hand: %d steps %d knocks", r.plus + r.minus,
          r.knocks);
}

static void test_twist(void)
{
    run_t r;
    run_init(&r, DIAL_NORMAL);  // (a detent of 18 degrees)
    idle(&r, 1, 500);
    twist(&r, 95, 120);
    idle(&r, 1, 800);
    CHECK(r.steps == 5 && r.minus == 0, "95 cw: %d steps (%d back)", r.steps, r.minus);
    twist(&r, -95, 200);
    idle(&r, 1, 800);
    CHECK(r.steps == 0 && r.minus == 5, "95 ccw: %d net, %d back", r.steps, r.minus);
    // a slow twist under the dead band gives nothing
    run_init(&r, DIAL_NORMAL);
    twist(&r, 30, 6);
    CHECK(r.plus + r.minus == 0, "slow drift: %d steps", r.plus + r.minus);
    // the hysteresis: 40 forward then 30 back gives 2 forward and only 1 back (the first step back needs 24)
    run_init(&r, DIAL_NORMAL);
    twist(&r, 40, 100);
    twist(&r, -30, 100);
    CHECK(r.plus == 2 && r.minus == 1, "hysteresis: %d forward %d back", r.plus, r.minus);
    // the sensitivity: 60 degrees = 2 steps LOW (24), 4 steps HIGH (14)
    run_init(&r, DIAL_LOW);
    twist(&r, 60, 120);
    CHECK(r.steps == 2, "LOW 60: %d", r.steps);
    run_init(&r, DIAL_HIGH);
    twist(&r, 60, 120);
    CHECK(r.steps == 4, "HIGH 60: %d", r.steps);
    // hand tremor: 8 Hz, 10 deg/s on the screen axis for 10 s
    run_init(&r, DIAL_HIGH);
    float a[3], w[3];
    for (int i = 0; i < 10 * HZ; i++) {
        scene_t s = {1, 10.0f * sinf(2 * PI_F * 8.0f * i / HZ), 0};
        sample(&s, a, w);
        feed(&r, a, w);
    }
    CHECK(r.plus + r.minus == 0, "tremor: %d steps", r.plus + r.minus);
    // a wave of the board (the turn is mostly about another axis) is no twist
    run_init(&r, DIAL_NORMAL);
    for (int i = 0; i < 2 * HZ; i++) {
        scene_t s = {1, 40.0f, 0};
        sample(&s, a, w);
        w[0] += 2.0f;  // (115 deg/s about x)
        feed(&r, a, w);
    }
    CHECK(r.plus + r.minus == 0, "wave: %d steps", r.plus + r.minus);
    // one bad reading of the sensor (600 deg/s) late after a busy task (50 ms): no step
    run_init(&r, DIAL_HIGH);
    idle(&r, 1, 500);
    for (int k = 0; k < 5; k++) {
        scene_t s = {1, 600.0f, 0};
        sample(&s, a, w);
        r.t += 45000;
        feed(&r, a, w);
        idle(&r, 1, 300);
    }
    CHECK(r.plus + r.minus == 0, "bad readings: %d steps", r.plus + r.minus);
}

static void test_knock(void)
{
    run_t r;
    // one knock on a still board in a hand: one knock, told after the window of a double
    run_init(&r, DIAL_NORMAL);
    idle(&r, 1, 1000);
    const int64_t at = r.t;
    knock(&r, 0.5f, 1, -1);
    idle(&r, 1, 1000);
    CHECK(r.knocks == 1 && r.doubles == 0 && r.refused == 0, "knock: %d knocks %d doubles %d refused (%s)", r.knocks,
          r.doubles, r.refused, dial_core_why(r.why));
    CHECK(r.knock_at - at >= DIAL_DOUBLE_MS * 1000LL && r.knock_at - at < (DIAL_DOUBLE_MS + 100) * 1000LL,
          "knock told after %lld ms", (long long)((r.knock_at - at) / 1000));
    // on a desk
    run_init(&r, DIAL_NORMAL);
    idle(&r, 0, 1000);
    knock(&r, 0.5f, 0, -1);
    idle(&r, 0, 1000);
    CHECK(r.knocks == 1, "desk knock: %d", r.knocks);
    // a double knock: one double, no single
    run_init(&r, DIAL_NORMAL);
    idle(&r, 1, 1000);
    knock(&r, 0.5f, 1, -1);
    idle(&r, 1, 100);
    knock(&r, 0.5f, 1, -1);
    idle(&r, 1, 1000);
    CHECK(r.doubles == 1 && r.knocks == 0, "double: %d doubles %d singles %d refused (%s)", r.doubles, r.knocks,
          r.refused, dial_core_why(r.why));
    // two knocks 1 s apart: two singles
    run_init(&r, DIAL_NORMAL);
    idle(&r, 1, 1000);
    knock(&r, 0.5f, 1, -1);
    idle(&r, 1, 1000);
    knock(&r, 0.5f, 1, -1);
    idle(&r, 1, 1000);
    CHECK(r.knocks == 2 && r.doubles == 0, "two singles: %d knocks %d doubles", r.knocks, r.doubles);
    // the sensitivity: a soft knock (0.24 g) only on HIGH
    run_init(&r, DIAL_NORMAL);
    idle(&r, 1, 1000);
    knock(&r, 0.24f, 1, -1);
    idle(&r, 1, 1000);
    CHECK(r.knocks == 0, "soft on NORMAL: %d", r.knocks);
    run_init(&r, DIAL_HIGH);
    idle(&r, 1, 1000);
    knock(&r, 0.24f, 1, -1);
    idle(&r, 1, 1000);
    CHECK(r.knocks == 1, "soft on HIGH: %d", r.knocks);
}

static void test_reject(void)
{
    run_t r;
    // a finger tap on the glass shakes the board: the touch comes 20 ms after the bump (or 60 ms before it)
    run_init(&r, DIAL_HIGH);
    idle(&r, 1, 1000);
    knock(&r, 0.5f, 1, 20);
    idle(&r, 1, 1000);
    CHECK(r.knocks == 0 && r.doubles == 0 && r.refused == 1 && r.why == DIAL_TOUCH, "finger tap: %d knocks (%s)",
          r.knocks, dial_core_why(r.why));
    run_init(&r, DIAL_HIGH);
    idle(&r, 1, 1000);
    dial_core_touch(&r.d, r.t - 60000, false);
    knock(&r, 0.5f, 1, -1);
    idle(&r, 1, 1000);
    CHECK(r.knocks == 0 && r.why == DIAL_TOUCH, "lift: %d knocks (%s)", r.knocks, dial_core_why(r.why));
    // a touch 400 ms before: a knock
    run_init(&r, DIAL_HIGH);
    idle(&r, 1, 1000);
    dial_core_touch(&r.d, r.t - 400000, false);
    knock(&r, 0.5f, 1, -1);
    idle(&r, 1, 1000);
    CHECK(r.knocks == 1, "touch long before: %d knocks (%s)", r.knocks, dial_core_why(r.why));
    // a knock during a twist
    run_init(&r, DIAL_HIGH);
    idle(&r, 1, 500);
    twist(&r, 50, 120);
    knock(&r, 0.5f, 1, -1);
    twist(&r, 50, 120);
    idle(&r, 1, 1000);
    CHECK(r.knocks == 0 && r.doubles == 0, "knock in a twist: %d (%s)", r.knocks, dial_core_why(r.why));
    // walking: no knock, no step
    run_init(&r, DIAL_HIGH);
    walk(&r, 30000);
    CHECK(r.knocks == 0 && r.doubles == 0 && r.plus + r.minus == 0, "walking: %d knocks %d doubles %d steps", r.knocks,
          r.doubles, r.plus + r.minus);
    // shaking: 4 Hz, 0.6 g, the board turns back and forth: nothing
    run_init(&r, DIAL_HIGH);
    idle(&r, 1, 1000);
    float a[3], w[3];
    for (int i = 0; i < 3 * HZ; i++) {
        scene_t s = {1, 0, 0};
        sample(&s, a, w);
        a[0] += 0.6f * sinf(2 * PI_F * 4.0f * i / HZ);
        w[1] += 1.5f * cosf(2 * PI_F * 4.0f * i / HZ);
        feed(&r, a, w);
    }
    idle(&r, 1, 1000);
    CHECK(r.knocks == 0 && r.doubles == 0 && r.plus + r.minus == 0, "shake: %d knocks %d doubles %d steps", r.knocks,
          r.doubles, r.plus + r.minus);
    // a drop on the desk (a long hard burst): nothing
    run_init(&r, DIAL_HIGH);
    idle(&r, 1, 1000);
    knock(&r, 4.0f, 1, -1);
    idle(&r, 1, 1000);
    CHECK(r.knocks == 0, "drop: %d knocks", r.knocks);
}

// a trace that a board recorded ("imu trace": t_us,ax,ay,az,wx,wy,wz on each line; # = a comment); the name tells the
// expected result: dial_still_*.csv = no step and no knock, dial_handled_*.csv = no knock (a board in a hand: its
// turns can give steps)
static void test_file(const char *path)
{
    FILE *f = fopen(path, "r");
    if (!f) {
        CHECK(0, "no trace %s", path);
        return;
    }
    run_t r;
    run_init(&r, DIAL_HIGH);
    char ln[160];
    int n = 0;
    while (fgets(ln, sizeof ln, f)) {
        long long t;
        float a[3], w[3];
        if (sscanf(ln, "%lld,%f,%f,%f,%f,%f,%f", &t, &a[0], &a[1], &a[2], &w[0], &w[1], &w[2]) != 7) {
            continue;
        }
        dial_out_t o;
        dial_core_feed(&r.d, t, a, w, &o);
        r.plus += o.steps > 0 ? o.steps : 0;
        r.minus += o.steps < 0 ? -o.steps : 0;
        r.knocks += o.knocks + o.doubles;
        n++;
    }
    fclose(f);
    CHECK(n > 1000, "%s: %d samples", path, n);
    if (strstr(path, "still")) {
        CHECK(r.plus + r.minus == 0 && r.knocks == 0, "%s: %d steps %d knocks", path, r.plus + r.minus, r.knocks);
    }
    if (strstr(path, "handled")) {
        CHECK(r.knocks == 0, "%s: %d knocks", path, r.knocks);
    }
}

int main(int argc, char **argv)
{
    test_still();
    test_twist();
    test_knock();
    test_reject();
    for (int i = 1; i < argc; i++) {
        test_file(argv[i]);
    }
    if (s_fail) {
        printf("DIAL: %d FAILED\n", s_fail);
        return 1;
    }
    printf("DIAL OK (%d recorded traces)\n", argc - 1);
    return 0;
}
