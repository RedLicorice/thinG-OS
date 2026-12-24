// THE LED RING, the pure part (led_ring.c): the state and the colours of the LEDs at a time. No clock, no driver: the unit
// test tests/unit/test_led_ring.c compiles it.
//
// The place 0 is the LED at the top of the picture, and the places go clockwise. From the lowest to the highest rank:
// 1. the glow: a weak light of the accent colour while the screen is on;
// 2. the spark: a light that goes one place on at each step of the knob, with a tail, and fades;
// 3. the arc: a value (the volume) from the top clockwise, for a moment;
// 4. the notice: three slow breaths;
// 5. the start animation of the board (startup_anim.h): a flash at its burst, a flash at the explosion of the logo, a
//    light that turns with the pieces and stops at the top, then the glow. While the logo waits for the system, a light
//    turns on the ring;
// 6. the alarm: two pulses a second until its end (under 3 a second: no risk for people sensitive to flashes).
#pragma once
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#define LR_MAX       24  // the most LEDs
#define LR_FRAME_MS  20  // the time between two frames while something moves
#define LR_SPARK_MS  900
#define LR_ARC_MS    1500
#define LR_ARC_FADE  400
#define LR_BREATH_MS 900
#define LR_BREATHS   3
#define LR_PULSE_MS  500
#define LR_GLOW      0.10f  // the glow, as a part of the full light
#define LR_START_MS  2500
#define LR_HOLD_MS   1400  // the time of the animation stops here until the system is ready
#define LR_LAP_MS    1100  // one turn of the light in that time

typedef struct {
    int n;            // the LEDs
    float light;      // the full light (the setting of the user): 0 = off, 1 = all of the LED
    bool glow;        // the glow is on
    bool screen;      // the screen is on
    uint32_t accent;  // 0xRRGGBB, sRGB
    int pos, dir;     // the spark: its place, the way of its last step
    int64_t spark_at, arc_at, notice_at, alarm_at;  // ms: the start (0 = none)
    int64_t alarm_end;
#if CONFIG_TFN_STARTUP_ANIM
    int64_t start_at;  // the start animation
    int64_t start_go;  // the end of its hold (0 = the logo still waits for the system)
#endif
    float arc;  // 0..1 = the part of the ring; the part over 1 shows in the warm colour from the top again
} led_ring_t;

// adds the light k (0..1) of an sRGB colour to one LED: the LEDs are linear, the colours of the screen are not
static inline void lr_add(float px[3], uint32_t c, float k)
{
    for (int i = 0; i < 3; i++) {
        const float v = (float)(c >> (16 - 8 * i) & 0xFF) / 255.0f;
        px[i] += k * v * v;  // (a gamma of 2: near enough, and cheap)
    }
}

// the light of the arc on the place i for the part v of the ring: the last LED is on in part
static inline float lr_arc_part(float v, int i, int n)
{
    const float p = v * (float)n - (float)i;
    return p < 0 ? 0 : p > 1 ? 1 : p;
}

static inline float lr_wave(int64_t t, int period)
{
    return 0.5f - 0.5f * cosf(6.2831853f * (float)(t % period) / (float)period);
}

#if CONFIG_TFN_STARTUP_ANIM
// The start animation at t (seconds), on the place i: the times are those of startup_anim.c. rest = the light at its end.
static inline float lr_part(float t, float from, float len)
{
    const float u = (t - from) / len;
    return u < 0 ? 0 : u > 1 ? 1 : u;
}
// a light at an angle (from the top, clockwise) with a soft front and a long tail
static inline float lr_comet(float angle, int i, int n)
{
    const float behind = fmodf(angle - 360 * (float)i / (float)n + 720, 360);
    return behind > 330 ? (behind - 330) / 30 : expf(-behind / 75);
}
static inline float lr_start(float t, int i, int n, float rest)
{
    const float a = 1 - lr_part(t, 0.2f, 0.7f), b = 1 - lr_part(t, 1.61f, 0.5f), c = 1 - lr_part(t, 1.56f, 0.8f);
    const float all = t < 0.2f    ? 0.9f * lr_part(t, 0.15f, 0.05f)
                      : t < 1.56f ? 0.08f + 0.82f * a * a * a
                      : t < 1.61f ? 0.08f + 0.92f * lr_part(t, 1.56f, 0.05f)
                                  : 0.14f + 0.86f * b * b * b;
    const float comet = lr_part(t, 1.68f, 0.2f) * (1 - lr_part(t, 2.24f, 0.25f)), end = lr_part(t, 2.24f, 0.26f);
    return all + (rest - all) * end + comet * lr_comet(360 * (1 - c * c * c), i, n);
}
#endif

// The colours of the ring at now (ms) in rgb[n][3]. True: something moves, so the next frame is due in LR_FRAME_MS.
// False: the ring stays as it is until the state changes.
static inline bool led_ring_draw(const led_ring_t *r, int64_t now, uint8_t (*rgb)[3])
{
    float px[LR_MAX][3] = {0};
    const int n = r->n;
    const int64_t alarm = now - r->alarm_at, notice = now - r->notice_at, arc = now - r->arc_at,
                  spark = now - r->spark_at;
    const bool on_alarm = r->alarm_at && now < r->alarm_end;
    const bool on_notice = r->notice_at && notice < LR_BREATHS * LR_BREATH_MS;
    const bool on_arc = r->arc_at && arc < LR_ARC_MS + LR_ARC_FADE;
    const bool on_spark = r->spark_at && spark < LR_SPARK_MS;
#if CONFIG_TFN_STARTUP_ANIM
    const int64_t held = r->start_at ? now - r->start_at - LR_HOLD_MS : 0;  // (the time in the hold)
    const int64_t start = r->start_go ? LR_HOLD_MS + now - r->start_go : held > 0 ? LR_HOLD_MS : LR_HOLD_MS + held;
    const bool on_start = r->start_at && start < LR_START_MS;
#else
    const bool on_start = false;
#endif
    const bool moves = r->light > 0 && (on_alarm || on_start || on_notice || on_arc || on_spark);
    // the glow goes down under the arc and comes back while the arc fades
    const float away = !on_arc ? 0 : arc < LR_ARC_MS ? 1 : 1 - (float)(arc - LR_ARC_MS) / LR_ARC_FADE;
    for (int i = 0; i < n && r->light > 0; i++) {
        if (on_alarm) {
            lr_add(px[i], 0xFFA030, lr_wave(alarm, LR_PULSE_MS));
#if CONFIG_TFN_STARTUP_ANIM
        } else if (on_start) {
            lr_add(px[i], r->accent, lr_start((float)start / 1000, i, n, r->glow ? LR_GLOW : 0));
            if (held > 0 && !r->start_go) {
                lr_add(px[i], r->accent,
                       0.45f * lr_part((float)held, 0, 300) *
                               lr_comet(360 * (float)(held % LR_LAP_MS) / LR_LAP_MS, i, n));
            }
#endif
        } else if (on_notice) {
            lr_add(px[i], r->accent, LR_GLOW + 0.7f * lr_wave(notice, LR_BREATH_MS));
        } else {
            if (r->glow && r->screen) {
                lr_add(px[i], r->accent, LR_GLOW * (1 - away));
            }
            if (on_arc) {
                lr_add(px[i], r->accent, away * 0.6f * lr_arc_part(r->arc, i, n));
                lr_add(px[i], 0xFF3010, away * 0.6f * lr_arc_part(r->arc - 1, i, n));
            } else if (on_spark) {
                static const float TAIL[3] = {1.0f, 0.3f, 0.08f};
                const int back = (((r->pos - i) * r->dir) % n + n) % n;  // the places behind the spark
                const float k = 1 - (float)spark / LR_SPARK_MS;
                lr_add(px[i], r->accent, back < 3 ? TAIL[back] * k * k : 0);
            }
        }
    }
    for (int i = 0; i < n; i++) {
        for (int c = 0; c < 3; c++) {
            const float v = px[i][c] * r->light * 255.0f + 0.5f;
            rgb[i][c] = (uint8_t)(v > 255 ? 255 : v);
        }
    }
    return moves;
}
