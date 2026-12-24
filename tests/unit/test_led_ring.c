// The unit test of the ring of lights (main/led_ring_core.h): what shows for each event, its end, its place.
// Build and run: python tests/unit/run.py
#define CONFIG_TFN_STARTUP_ANIM 1
#include "led_ring_core.h"
#include <stdio.h>
#include <stdlib.h>

static int s_fail;
#define CHECK(c)                                                                                                       \
    do {                                                                                                               \
        if (!(c)) {                                                                                                    \
            printf("FAIL line %d: %s\n", __LINE__, #c);                                                                \
            s_fail++;                                                                                                  \
        }                                                                                                              \
    } while (0)

static uint8_t s_px[LR_MAX][3];

static led_ring_t ring(void)
{
    return (led_ring_t){.n = 12, .light = 1, .glow = true, .screen = true, .accent = 0xFFFFFF, .dir = 1};
}

static int lit(int above)
{
    int n = 0;
    for (int i = 0; i < 12; i++) {
        n += s_px[i][0] > above;
    }
    return n;
}

int main(void)
{
    led_ring_t r = ring();
    CHECK(!led_ring_draw(&r, 1000, s_px) && lit(0) == 12 && lit(40) == 0);  // the glow: still, weak, all of the ring
    r.screen = false;
    CHECK(!led_ring_draw(&r, 1000, s_px) && lit(0) == 0);
    // the spark: the brightest at its place, the tail behind it, on both sides of the place 0
    r.pos = 0;
    r.spark_at = 1000;
    CHECK(led_ring_draw(&r, 1000, s_px) && s_px[0][0] == 255 && s_px[11][0] > s_px[10][0] && s_px[1][0] == 0);
    r.dir = -1;
    CHECK(led_ring_draw(&r, 1000, s_px) && s_px[1][0] > s_px[2][0] && s_px[11][0] == 0);
    CHECK(!led_ring_draw(&r, 1000 + LR_SPARK_MS, s_px) && lit(0) == 0);
    // the arc: half of the ring from the top; over 1 the first LEDs get the warm colour too
    r = ring();
    r.arc = 0.5f;
    r.arc_at = 5000;
    CHECK(led_ring_draw(&r, 5000, s_px) && lit(0) == 6 && s_px[5][0] > 100 && s_px[6][0] == 0);
    r.arc = 1.25f;
    CHECK(led_ring_draw(&r, 5000, s_px) && lit(0) == 12 && s_px[2][0] > s_px[3][0]);
    CHECK(!led_ring_draw(&r, 5000 + LR_ARC_MS + LR_ARC_FADE, s_px) && lit(0) == 12 && lit(40) == 0);
    // the alarm is over the notice, also with the screen off, and it ends
    r.screen = false;
    r.notice_at = r.alarm_at = 9000;
    r.alarm_end = 11000;
    CHECK(led_ring_draw(&r, 9000 + LR_PULSE_MS / 2, s_px) && lit(200) == 12 && s_px[0][2] < 20);
    CHECK(led_ring_draw(&r, 11000, s_px) && lit(0) == 12);  // (the notice still breathes)
    CHECK(!led_ring_draw(&r, 9000 + LR_BREATHS * LR_BREATH_MS, s_px) && lit(0) == 0);
    // the start animation: dark, a flash, then a light that turns as long as the logo waits for the system
    r = ring();
    r.start_at = 1000;
    CHECK(led_ring_draw(&r, 1100, s_px) && lit(0) == 0);
    CHECK(led_ring_draw(&r, 1200, s_px) && lit(200) == 12);
    CHECK(led_ring_draw(&r, 2380, s_px) && lit(0) == 12 && lit(40) == 0);
    const int64_t turn = 1000 + LR_HOLD_MS + 5 * LR_LAP_MS;
    CHECK(led_ring_draw(&r, turn, s_px) && s_px[0][0] > s_px[11][0] && s_px[11][0] > s_px[10][0] && s_px[1][0] < 40);
    CHECK(led_ring_draw(&r, turn + LR_LAP_MS / 2, s_px) && s_px[6][0] > 100 && s_px[7][0] < 40);
    // the system is ready: a flash, the light that turns to the top, then the glow with no step
    r.start_go = 9000;
    CHECK(led_ring_draw(&r, 9000 + 1610 - LR_HOLD_MS, s_px) && lit(250) == 12);
    CHECK(led_ring_draw(&r, 9000 + 2240 - LR_HOLD_MS, s_px) && s_px[0][0] > 200 && s_px[11][0] > s_px[10][0] &&
          s_px[1][0] < s_px[0][0] / 2);
    CHECK(led_ring_draw(&r, 9000 + LR_START_MS - LR_HOLD_MS - 1, s_px));
    const int last = s_px[6][0];
    CHECK(!led_ring_draw(&r, 9000 + LR_START_MS - LR_HOLD_MS, s_px) && abs(last - s_px[6][0]) < 4);
    // the setting OFF: dark, and no frames
    r = ring();
    r.light = 0;
    r.alarm_at = 9000;
    r.alarm_end = 11000;
    CHECK(!led_ring_draw(&r, 9250, s_px) && lit(0) == 0);
    puts(s_fail ? "led_ring: FAIL" : "led_ring: OK");
    return s_fail != 0;
}
