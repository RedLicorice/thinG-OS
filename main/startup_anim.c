// THE START ANIMATION (startup_anim.h). A frame is a function of the time only: a slow frame makes the motion less
// smooth, never longer. All positions are pixels of a screen of 466 x 466 from its middle; the drawing functions scale
// them to the frame. The G is a small watch face: 53 ticks, one each 6 degrees, and the 7 free places are its opening.
// It runs on the app task. Its memory (about 90 KB of PSRAM) lives only while it runs.
#include "startup_anim.h"

#if CONFIG_TFN_STARTUP_ANIM

#include <math.h>
#include <string.h>
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "gfx.h"
#include "input.h"
#include "led_ring.h"
#include "settings.h"
#include "startup_anim_data.inc"

static const char *TAG = "start";

// ---------------------------------------------------------------- the times (seconds) and the sizes
#define T_BOOM  0.10f  // the light in the middle bursts
#define T_FORM  0.32f  // the first dot of "thin" leaves for its letter
#define T_TICKS 0.60f  // the ticks of the G start to light up
#define T_BANG  1.56f  // the G explodes
#define T_FACE  2.20f  // the home screen fades in
#define T_LAND  2.36f  // each piece is on its tick
#define T_END   2.50f

#define FLY   0.36f    // the flight of a dot into its letter
#define FILL  0.08f    // the time in which a letter fills
#define INK   19.0f    // a disc of this radius round each dot fills the letter
#define WAVE  1500.0f  // the speed of the wave of the G
#define SPIN  300.0f   // the turn of the pieces round the screen, degrees
#define ORBIT 219.0f   // the radius of their way

#define DOTS   ((int)(sizeof SA_DOTS / sizeof SA_DOTS[0]))
#define TICKS  53
#define PIECES 60
#define G_R    54.18f  // the outer radius of the G
#define G_W    3.53f   // the width of its ticks

#define SPARKS 790
#define DUST   240
#define LUT    256   // the steps of a glow, by the square of the distance
#define GLOW   1024  // the same for the light behind all

typedef struct {
    uint8_t r, g, b;
} col_t;
static const col_t WHITE = {238, 238, 255}, GOLD = {217, 178, 106}, GOLD_HI = {240, 220, 176}, HOT = {255, 244, 214};

typedef struct {
    float x, y;
} pt_t;
typedef struct {
    float way, far;  // the way out of the first burst: the direction, the distance
} burst_t;
typedef struct {
    float x, y, vx, vy, t0, life, size;
    uint8_t colour;
} spark_t;
typedef struct {
    burst_t b;
    pt_t to;
    float end, size;
    uint8_t colour;
} dust_t;
typedef struct {
    float angle, way, r_in, r_out, push, start, width;
    bool gold, hour;
} piece_t;
typedef struct {
    float scale, cx, cy;  // the frame: px = cx + x * scale
    uint32_t seed;
    burst_t dot[DOTS], tick[TICKS];
    piece_t piece[PIECES];
    spark_t spark[SPARKS];
    dust_t dust[DUST];
    col_t glow[3][LUT];  // white, gold, light gold
    uint16_t back[GLOW];
    int mx, my, mw, mh;  // the mask of "thin" in the frame
    uint8_t mask[];
} anim_t;

// ---------------------------------------------------------------- numbers
static inline float clamp01(float v)
{
    return v < 0 ? 0 : v > 1 ? 1 : v;
}
static inline float mix(float a, float b, float u)
{
    return a + (b - a) * u;
}
static inline float seg(float t, float from, float len)
{
    return clamp01((t - from) / len);
}
static inline float smooth(float u)
{
    return u * u * (3 - 2 * u);
}
static inline float out3(float u)
{
    return 1 - (1 - u) * (1 - u) * (1 - u);
}
static inline float inout3(float u)
{
    return u < 0.5f ? 4 * u * u * u : 1 - 4 * (1 - u) * (1 - u) * (1 - u);
}
static inline float inout2(float u)
{
    return u < 0.5f ? 2 * u * u : 1 - 2 * (1 - u) * (1 - u);
}
static inline float out_back(float u)  // it goes over the end and comes back
{
    const float v = u - 1;
    return u <= 0 ? 0 : 1 + 3 * v * v * v + 2 * v * v;
}
static inline pt_t polar(float r, float deg)
{
    const float a = deg * 0.01745329f;
    return (pt_t){r * fcos(a), r * fsin(a)};
}
static inline float deg_of(float x, float y)
{
    return atan2f(y, x) * 57.29578f;
}
static inline col_t col_mix(col_t a, col_t b, float u)
{
    return (col_t){(uint8_t)mix(a.r, b.r, u), (uint8_t)mix(a.g, b.g, u), (uint8_t)mix(a.b, b.b, u)};
}
static float rnd(anim_t *a)  // 0..1; the same numbers at each start
{
    a->seed = a->seed * 1664525u + 1013904223u;
    return (float)(a->seed >> 8) / 16777216.0f;
}

// ---------------------------------------------------------------- pixels
static inline uint16_t *row_of(int y)
{
    return g_fb + y * gfx_w;
}
static inline int imax(int a, int b)
{
    return a > b ? a : b;
}
static inline int imin(int a, int b)
{
    return a < b ? a : b;
}
static inline void px_mix(uint16_t *p, col_t c, int k)  // k = 0..256
{
    const int d = __builtin_bswap16(*p), r = d >> 11, g = d >> 5 & 63, b = d & 31;
    const int v = (r + (((c.r >> 3) - r) * k >> 8)) << 11 | (g + (((c.g >> 2) - g) * k >> 8)) << 5 |
                  (b + (((c.b >> 3) - b) * k >> 8));
    *p = __builtin_bswap16((uint16_t)v);
}
static inline void px_add(uint16_t *p, col_t c, int k)
{
    const int d = __builtin_bswap16(*p);
    const int r = imin(31, (d >> 11) + (c.r * k >> 11)), g = imin(63, (d >> 5 & 63) + (c.g * k >> 10)),
              b = imin(31, (d & 31) + (c.b * k >> 11));
    *p = __builtin_bswap16((uint16_t)(r << 11 | g << 5 | b));
}

// a thick line with round ends and a smooth edge; a point is a disc
static void line(const anim_t *a, pt_t p, pt_t q, float width, col_t c, float alpha)
{
    const float x0 = a->cx + p.x * a->scale, y0 = a->cy + p.y * a->scale, dx = (q.x - p.x) * a->scale,
                dy = (q.y - p.y) * a->scale, r = width * a->scale / 2, len2 = dx * dx + dy * dy,
                inv = len2 > 0.0001f ? 1 / len2 : 0, far2 = (r + 0.5f) * (r + 0.5f),
                in2 = r > 0.5f ? (r - 0.5f) * (r - 0.5f) : 0;
    const int k = (int)(alpha * 256);
    if (r <= 0 || k <= 0) {
        return;
    }
    const int xa = imax(0, (int)floorf(fminf(x0, x0 + dx) - r - 0.5f)),
              xb = imin(gfx_w - 1, (int)ceilf(fmaxf(x0, x0 + dx) + r + 0.5f)),
              ya = imax(0, (int)floorf(fminf(y0, y0 + dy) - r - 0.5f)),
              yb = imin(gfx_h - 1, (int)ceilf(fmaxf(y0, y0 + dy) + r + 0.5f));
    for (int y = ya; y <= yb; y++) {
        uint16_t *row = row_of(y);
        const float py = (float)y + 0.5f - y0;
        for (int x = xa; x <= xb; x++) {
            const float px = (float)x + 0.5f - x0, u = clamp01((px * dx + py * dy) * inv), ex = px - u * dx,
                        ey = py - u * dy, d2 = ex * ex + ey * ey;
            if (d2 < far2) {
                px_mix(row + x, c, d2 <= in2 ? k : (int)((float)k * clamp01(r + 0.5f - sqrtf(d2))));
            }
        }
    }
}
static void disc(const anim_t *a, float x, float y, float r, col_t c)
{
    line(a, (pt_t){x, y}, (pt_t){x, y}, 2 * r, c, 1);
}

// a small light: it adds to the picture. size = its diameter
static void glow(const anim_t *a, float x, float y, float size, int colour, float alpha)
{
    const float r = size * a->scale / 2, x0 = a->cx + x * a->scale, y0 = a->cy + y * a->scale;
    const int k = (int)(clamp01(alpha) * 256);
    if (r < 0.5f || k < 3) {
        return;
    }
    const float step = (float)LUT / (r * r);
    const int xa = imax(0, (int)(x0 - r)), xb = imin(gfx_w - 1, (int)(x0 + r)), ya = imax(0, (int)(y0 - r)),
              yb = imin(gfx_h - 1, (int)(y0 + r));
    for (int py = ya; py <= yb; py++) {
        uint16_t *row = row_of(py);
        const float dy = (float)py + 0.5f - y0;
        for (int px = xa; px <= xb; px++) {
            const float dx = (float)px + 0.5f - x0;
            const int i = (int)((dx * dx + dy * dy) * step);
            if (i < LUT) {
                px_add(row + px, a->glow[colour][i], k);
            }
        }
    }
}

// one part of a ring in one row
static void ring_span(uint16_t *row, int from, int to, float x0, float dy2, float r, float half, int k)
{
    for (int x = imax(0, from); x <= imin(gfx_w - 1, to); x++) {
        const float dx = (float)x + 0.5f - x0, d = fabsf(sqrtf(dx * dx + dy2) - r);
        if (d < half + 0.5f) {
            px_add(row + x, GOLD_HI, (int)((float)k * clamp01(half + 0.5f - d)));
        }
    }
}
// a thin circle of light round (x, 0)
static void ring(const anim_t *a, float x, float radius, float width, float alpha)
{
    const float r = radius * a->scale, half = width * a->scale / 2, x0 = a->cx + x * a->scale, out = r + half + 1,
                in = r - half - 1;
    for (int y = 0; y < gfx_h; y++) {
        const float dy = (float)y + 0.5f - a->cy, dy2 = dy * dy;
        if (dy2 >= out * out) {
            continue;
        }
        const float xo = sqrtf(out * out - dy2), xi = in > 0 && dy2 < in * in ? sqrtf(in * in - dy2) : 0;
        const int k = (int)(alpha * 256);
        ring_span(row_of(y), (int)(x0 - xo), (int)(x0 - xi), x0, dy2, r, half, k);
        ring_span(row_of(y), (int)(x0 + xi) + (xi <= 0), (int)(x0 + xo), x0, dy2, r, half, k);
    }
}

// ---------------------------------------------------------------- the start: the tables and the particles
// the colour of a glow at u = 0..1 from its middle
static col_t glow_at(col_t c, float u)
{
    const float k = u < 0.16f ? mix(1, 0.95f, u / 0.16f)
                    : u < 0.4f ? mix(0.95f, 0.28f, (u - 0.16f) / 0.24f)
                               : mix(0.28f, 0, clamp01((u - 0.4f) / 0.6f));
    return col_mix((col_t){0, 0, 0}, col_mix((col_t){255, 255, 255}, c, clamp01(u / 0.16f)), k);
}

static int mask_px(int x, int y)
{
    if (x < 0 || y < 0 || x >= SA_THIN_W || y >= SA_THIN_H) {
        return 0;
    }
    const uint8_t two = SA_THIN[(y * SA_THIN_W + x) / 2];
    return (x & 1 ? two & 15 : two >> 4) * 17;
}
// the mask of "thin" in the size of the frame
static void mask_make(anim_t *a)
{
    for (int y = 0; y < a->mh; y++) {
        for (int x = 0; x < a->mw; x++) {
            const float sx = ((float)(a->mx + x) + 0.5f) / a->scale - SA_THIN_X - 0.5f,
                        sy = ((float)(a->my + y) + 0.5f) / a->scale - SA_THIN_Y - 0.5f;
            const int ix = (int)floorf(sx), iy = (int)floorf(sy);
            const float u = sx - (float)ix, v = sy - (float)iy;
            const float top = mix((float)mask_px(ix, iy), (float)mask_px(ix + 1, iy), u),
                        low = mix((float)mask_px(ix, iy + 1), (float)mask_px(ix + 1, iy + 1), u);
            a->mask[y * a->mw + x] = (uint8_t)(mix(top, low, v) + 0.5f);
        }
    }
}

static inline float tick_angle(int i)  // from 1 o'clock, counter-clockwise, to 3 o'clock
{
    return -48.0f - 6.0f * (float)i;
}
static inline float tick_in(int i)  // the inner end: the ticks get longer, the last one is the bar of the G
{
    const float u = (float)i / (TICKS - 1);
    return i == TICKS - 1 ? -3.78f : G_R - G_W / 2 - mix(6.93f, 28.98f, u * sqrtf(u));
}
static inline float dot_late(int i)  // the dots land from left to right
{
    return (SA_DOTS[i].x + 190) / 380 * 0.2f;
}
static inline float tick_late(int i)
{
    return 0.4f * (float)i / (TICKS - 1);
}

static void spark_put(anim_t *a, int i, pt_t at, float t0, float speed, float way, float life, float size, int colour)
{
    const pt_t v = polar(speed, way);
    a->spark[i] = (spark_t){at.x, at.y, v.x, v.y, t0, life, size, (uint8_t)colour};
}
static int warm(anim_t *a, float white)  // a colour: white for this part of them, else one of the two golds
{
    return rnd(a) < white ? 0 : rnd(a) < 0.5f ? 1 : 2;
}
static void sparks_make(anim_t *a)
{
    int n = 0;
    for (int i = 0; i < 300; i++) {  // the first burst
        const float u = rnd(a);
        spark_put(a, n++, (pt_t){0, 0}, T_BOOM + rnd(a) * 0.05f, 160 + 1250 * powf(u, 1.6f), rnd(a) * 360,
                  0.35f + 0.75f * rnd(a), 7 + 13 * rnd(a), warm(a, 0.3f));
    }
    for (int i = 0; i < 260; i++) {  // the explosion of the G
        const pt_t p = polar(G_R * sqrtf(rnd(a)), rnd(a) * 360);
        spark_put(a, n++, (pt_t){SA_G_X + p.x, p.y}, T_BANG + rnd(a) * 0.03f, 120 + 1500 * powf(rnd(a), 1.5f),
                  deg_of(p.x, p.y) + 30 * (rnd(a) - 0.5f), 0.3f + 0.5f * rnd(a), 7 + 13 * rnd(a), warm(a, 0.15f));
    }
    for (int i = 0; n < SPARKS; i++) {  // the letters, when the wave gets to them
        const float x = SA_DOTS[i % DOTS].x + 9 * (rnd(a) - 0.5f), y = SA_DOTS[i % DOTS].y + 9 * (rnd(a) - 0.5f);
        spark_put(a, n++, (pt_t){x, y}, T_BANG + hypotf(x - SA_G_X, y) / WAVE, 90 + 620 * rnd(a),
                  deg_of(x - SA_G_X, y) + 90 * (rnd(a) - 0.5f), 0.25f + 0.4f * rnd(a), 6 + 8 * rnd(a),
                  rnd(a) < 0.8f ? 0 : 2);
    }
}
static void dust_make(anim_t *a)
{
    for (int i = 0; i < DUST; i++) {
        dust_t *d = &a->dust[i];
        d->b = (burst_t){rnd(a) * 360, 60 + 165 * sqrtf(rnd(a))};
        d->size = 6 + 7 * rnd(a);
        if (i % 2) {
            const int k = i / 2 % DOTS;
            d->to = (pt_t){SA_DOTS[k].x, SA_DOTS[k].y};
            d->end = T_FORM + FLY - 0.04f + dot_late(k) + rnd(a) * 0.08f;
            d->colour = rnd(a) < 0.6f ? 0 : 2;
        } else {
            const int k = i / 2 % TICKS;
            const pt_t p = polar(G_R, tick_angle(k));
            d->to = (pt_t){SA_G_X + p.x, p.y};
            d->end = T_TICKS + 0.1f + tick_late(k) + rnd(a) * 0.08f;
            d->colour = (uint8_t)warm(a, 0);
        }
    }
}
// the 60 pieces of the explosion: the ticks of the G keep their angle, 7 dots of the letters take the free places
static void pieces_make(anim_t *a)
{
    static const uint8_t FROM[PIECES - TICKS] = {3, 9, 16, 22, 29, 36, 43};
    for (int i = 0; i < PIECES; i++) {
        piece_t *p = &a->piece[i];
        if (i < TICKS) {
            *p = (piece_t){.angle = tick_angle(i), .way = tick_angle(i), .r_in = tick_in(i), .r_out = G_R - G_W / 2,
                           .start = T_BANG, .width = G_W, .gold = true};
        } else {
            const float x = SA_DOTS[FROM[i - TICKS]].x - SA_G_X, y = SA_DOTS[FROM[i - TICKS]].y, r = hypotf(x, y);
            *p = (piece_t){.angle = -42.0f + 6.0f * (float)(i - TICKS), .way = deg_of(x, y), .r_in = r, .r_out = r,
                           .start = T_BANG + r / WAVE, .width = 10.3f};
        }
        p->push = 70 + 110 * rnd(a);
        p->hour = (int)p->angle % 30 == 0;
    }
}

static anim_t *anim_make(void)
{
    const float scale = (float)gfx_w / 466.0f;
    const int mx = (int)(SA_THIN_X * scale), my = (int)(SA_THIN_Y * scale),
              mw = (int)ceilf((SA_THIN_X + SA_THIN_W) * scale) + 1 - mx,
              mh = (int)ceilf((SA_THIN_Y + SA_THIN_H) * scale) + 1 - my;
    anim_t *a = heap_caps_calloc(1, sizeof *a + (size_t)(mw * mh), MALLOC_CAP_SPIRAM);
    if (!a) {
        return NULL;
    }
    a->scale = scale;
    a->cx = (float)gfx_w / 2;
    a->cy = (float)gfx_h / 2;
    a->seed = 11;
    a->mx = mx;
    a->my = my;
    a->mw = mw;
    a->mh = mh;
    mask_make(a);
    for (int i = 0; i < LUT; i++) {
        const float u = sqrtf(((float)i + 0.5f) / LUT);
        a->glow[0][i] = glow_at(WHITE, u);
        a->glow[1][i] = glow_at(GOLD, u);
        a->glow[2][i] = glow_at(GOLD_HI, u);
    }
    for (int i = 0; i < DOTS + TICKS; i++) {
        burst_t *b = i < DOTS ? &a->dot[i] : &a->tick[i - DOTS];
        *b = (burst_t){fmodf((float)i * 137.508f, 360), 80 + 135 * sqrtf(rnd(a))};
    }
    sparks_make(a);
    dust_make(a);
    pieces_make(a);
    return a;
}

// ---------------------------------------------------------------- the picture
// the light behind all: the first burst in the middle, or the explosion of the G. It also clears the frame.
static void draw_back(anim_t *a, float t)
{
    float x = 0, small, big, k_small = 1, k_big = 0.7f;
    if (t < T_BANG) {
        const float grow = 1 - out3(seg(t, 0.01f, 0.07f)), pull = seg(t, 0.08f, 0.04f), u = 1 - seg(t, 0.12f, 0.07f);
        float core = 1 - grow;
        core = t > 0.08f ? mix(1, 0.35f, pull * pull * pull) : core;
        core = t > 0.12f ? mix(0.35f, 3.4f, 1 - u * u * u * u) : core;
        core = t > 0.19f ? 3.4f * (1 - out3(seg(t, 0.19f, 0.3f))) : core;
        small = 74 * core;
        big = 190 * fmaxf(0, core - 0.6f);
    } else {
        const float flash = t < T_BANG + 0.05f ? out3(seg(t, T_BANG, 0.05f)) : 1 - out3(seg(t, T_BANG + 0.05f, 0.32f));
        x = SA_G_X;
        small = 330 * flash;
        big = 760 * flash;
    }
    const float rs = small * a->scale / 2, rb = big * a->scale / 2, r = fmaxf(rs, rb);
    if (r < 1) {
        gfx_fill(0);
        return;
    }
    for (int i = 0; i < GLOW; i++) {
        const float d = r * sqrtf(((float)i + 0.5f) / GLOW);
        const col_t s = d < rs ? glow_at(GOLD_HI, d / rs) : (col_t){0, 0, 0}, b = d < rb ? glow_at(GOLD, d / rb) : (col_t){0, 0, 0};
        a->back[i] = 0;
        px_add(&a->back[i], s, (int)(k_small * 256));
        px_add(&a->back[i], b, (int)(k_big * 256));
    }
    const float x0 = a->cx + x * a->scale, step = GLOW / (r * r);
    for (int y = 0; y < gfx_h; y++) {
        uint16_t *row = row_of(y);
        const float dy = (float)y + 0.5f - a->cy, half2 = r * r - dy * dy, half = half2 > 0 ? sqrtf(half2) : 0;
        const int xa = imin(gfx_w, imax(0, (int)(x0 - half))), xb = imin(gfx_w, imax(xa, (int)(x0 + half)));
        memset(row, 0, (size_t)xa * sizeof *row);
        for (int px = xa; px < xb; px++) {
            const float dx = (float)px + 0.5f - x0;
            row[px] = a->back[imin(GLOW - 1, (int)((dx * dx + dy * dy) * step))];
        }
        memset(row + xb, 0, (size_t)(gfx_w - xb) * sizeof *row);
    }
}

static pt_t burst_at(const burst_t *b, float t)
{
    return polar(b->far * (1 - expf(-6.5f * (t - T_BOOM))), b->way + 55 * (t - T_BOOM));
}
static inline pt_t between(pt_t a, pt_t b, float u)
{
    return (pt_t){mix(a.x, b.x, u), mix(a.y, b.y, u)};
}

static void draw_lights(const anim_t *a, float t)
{
    for (int i = 0; i < SPARKS; i++) {
        const spark_t *s = &a->spark[i];
        const float age = t - s->t0, u = age / s->life;
        if (u > 0 && u < 1) {
            const float run = (1 - expf(-4.6f * age)) / 4.6f;
            glow(a, s->x + s->vx * run, s->y + s->vy * run, s->size * (1 - 0.5f * u), s->colour,
                 (1 - u) * sqrtf(1 - u) * 0.95f);
        }
    }
    for (int i = 0; i < DUST && t > T_BOOM; i++) {
        const dust_t *d = &a->dust[i];
        const float u = (t - T_BOOM) / (d->end - T_BOOM);
        if (u < 1) {
            const pt_t p = between(burst_at(&d->b, t), d->to, smooth(seg(u, 0.35f, 0.65f)));
            glow(a, p.x, p.y, d->size, d->colour, 0.85f);
        }
    }
    const float r = out3(seg(t, T_BOOM, 0.55f)), wave = (t - T_BANG) * WAVE;
    if (r > 0 && r < 1) {
        ring(a, 0, 232 * r, 5 * (1 - r) + 0.5f, (1 - r) * sqrtf(1 - r));
    }
    if (wave > 0 && wave < 420) {
        ring(a, SA_G_X, wave, 7 * (1 - wave / 420) + 1, 0.9f * (1 - wave / 420));
    }
}

// how full a letter is: it fills when its last dot lands
static float ink_of(int letter, float t)
{
    float last = 0;
    for (int i = 0; i < DOTS; i++) {
        last = SA_DOTS[i].letter == letter ? fmaxf(last, dot_late(i)) : last;
    }
    const float u = 1 - seg(t, T_FORM + FLY + last - 0.02f, FILL);
    return 1 - u * u;
}
// a letter: its mask inside the discs of the ink (r = their radius; 0 = the letter is full), outside of the wave
static void draw_letter(const anim_t *a, int letter, float ink, float wave)
{
    const int x0 = letter ? (int)(SA_THIN_END[letter - 1] * a->scale) : 0,
              x1 = imin(a->mw, (int)ceilf(SA_THIN_END[letter] * a->scale) + 1);
    const float gx = a->cx + SA_G_X * a->scale, wave2 = wave > 0 ? wave * wave * a->scale * a->scale : 0;
    for (int y = 0; y < a->mh; y++) {
        uint16_t *row = row_of(a->my + y) + a->mx;
        const uint8_t *m = a->mask + y * a->mw;
        const float py = (float)(a->my + y) + 0.5f - a->cy;
        for (int x = x0; x < x1; x++) {
            const float px = (float)(a->mx + x) + 0.5f;
            if (!m[x] || (px - gx) * (px - gx) + py * py < wave2) {
                continue;
            }
            float k = 1;
            if (ink < 1) {
                float near2 = 1e9f;
                const float ux = (px - a->cx) / a->scale, uy = py / a->scale;
                for (int i = 0; i < DOTS; i++) {
                    const float dx = SA_DOTS[i].x - ux, dy = SA_DOTS[i].y - uy;
                    near2 = SA_DOTS[i].letter == letter ? fminf(near2, dx * dx + dy * dy) : near2;
                }
                k = clamp01((mix(5.17f, INK, ink) - sqrtf(near2)) * a->scale + 0.5f);
            }
            px_mix(row + x, WHITE, (int)(k * (float)(m[x] + (m[x] >> 7))));
        }
    }
}
static void draw_thin(const anim_t *a, float t)
{
    const float wave = (t - T_BANG) * WAVE;
    if (t < T_BOOM || wave > 400) {
        return;
    }
    float ink[4];
    for (int l = 0; l < 4; l++) {
        ink[l] = ink_of(l, t);
        if (ink[l] > 0) {
            draw_letter(a, l, ink[l], wave);
        }
    }
    for (int i = 0; i < DOTS; i++) {
        if (ink[SA_DOTS[i].letter] > 0) {
            continue;  // (a full letter has its own edge: no dot stands out of it)
        }
        const float from = T_FORM + dot_late(i), pop = out3(seg(t, from + FLY - 0.14f, 0.14f));
        const pt_t p = between(burst_at(&a->dot[i], t), (pt_t){SA_DOTS[i].x, SA_DOTS[i].y}, inout3(seg(t, from, FLY)));
        disc(a, p.x, p.y, mix(2.6f, 5.17f, pop), WHITE);
    }
}
static void draw_g(const anim_t *a, float t)
{
    if (t < T_BOOM || t >= T_BANG) {
        return;
    }
    const float u = seg(t, T_BANG - 0.12f, 0.12f), tight = u * u * u, size = 1 - 0.13f * tight, shine = seg(t, 1.08f, 0.42f);
    for (int i = 0; i < TICKS; i++) {
        const float f = inout3(seg(t, T_TICKS - 0.3f + tick_late(i), 0.4f)), out = G_R - G_W / 2;
        const float near = (shine * 1.4f - 0.2f - (float)i / (TICKS - 1)) / 0.12f;
        const col_t c = col_mix(GOLD, HOT, fmaxf(tight, shine > 0 && shine < 1 ? expf(-near * near) : 0));
        const pt_t end = polar(out * size, tick_angle(i) - 14 * tight), to = {SA_G_X + end.x, end.y};
        if (f < 1) {
            const pt_t p = between(burst_at(&a->tick[i], t), to, f);
            disc(a, p.x, p.y, 1.9f, c);
            continue;
        }
        const float grow = out_back(seg(t, T_TICKS + 0.06f + tick_late(i), 0.3f));
        const pt_t in = polar(mix(out, tick_in(i), grow) * size, tick_angle(i) - 14 * tight);
        line(a, (pt_t){SA_G_X + in.x, in.y}, to, G_W * size, c, 1);
    }
}

// the two ends of a piece: first straight out of the G, then on its way round the screen, then a tick of the face
static void piece_at(const piece_t *p, float t, pt_t end[2])
{
    const float age = fmaxf(0, t - p->start), away = p->push * (1 - expf(-9 * age)), s = smooth(seg(age, 0.03f, 0.46f)),
                land = smooth(seg(t, T_LAND - 0.2f, 0.2f)),
                angle = p->angle + SPIN * (out3(seg(t, T_BANG, T_LAND - T_BANG)) - 1);
    const pt_t dir = polar(1, p->way), turn = polar(1, angle);
    const float from[2] = {p->r_in + away, p->r_out + away},
                r[2] = {mix(ORBIT, p->hour ? 207.5f : 214.5f, land), mix(ORBIT, 222.7f, land)};
    for (int i = 0; i < 2; i++) {
        end[i] = between((pt_t){SA_G_X + dir.x * from[i], dir.y * from[i]}, (pt_t){turn.x * r[i], turn.y * r[i]}, s);
    }
}
static void draw_pieces(const anim_t *a, float t, float alpha)
{
    const float land = smooth(seg(t, T_LAND - 0.2f, 0.2f));
    for (int i = 0; i < PIECES; i++) {
        const piece_t *p = &a->piece[i];
        if (t < p->start) {
            continue;
        }
        const float w = mix(p->width, p->hour ? 3.5f : mix(3.4f, 2, land), smooth(seg(t, p->start, 0.35f)));
        const col_t c = p->gold ? GOLD : WHITE;
        pt_t now[2], old[2];
        piece_at(p, t, now);
        pt_t from = now[0];
        for (int k = 1; k <= 5 && land < 1; k++) {  // the tail: the places of the last 55 ms
            piece_at(p, fmaxf(p->start, t - 0.011f * (float)k), old);
            line(a, from, old[0], w * (1 - 0.1f * (float)k), c, 0.5f * (1 - (float)k / 6) * (1 - land));
            from = old[0];
        }
        line(a, now[0], now[1], w, p->gold ? col_mix(GOLD, HOT, 1 - seg(t, p->start, 0.25f)) : c, alpha);
    }
}

// the frame of the home screen, k = 0..32 of its light
static void fade(int k)
{
    uint16_t *p = g_fb;
    for (int i = gfx_w * gfx_h; i > 0; i--, p++) {
        if (*p) {
            // (green in the high half, red and blue in the low half: each has 5 free bits above it)
            uint32_t d = __builtin_bswap16(*p);
            d = ((d | d << 16) & 0x07E0F81F) * (uint32_t)k >> 5 & 0x07E0F81F;
            *p = __builtin_bswap16((uint16_t)(d | d >> 16));
        }
    }
}

static void frame(anim_t *a, float t, void (*home)(int64_t t))
{
    const float face = inout2(seg(t, T_FACE, T_END - T_FACE));
    if (face > 0) {
        home(esp_timer_get_time() / 1000);
        gfx_clip_reset();
        fade((int)(face * 32));
    } else {
        draw_back(a, t);
    }
    draw_lights(a, t);
    draw_thin(a, t);
    draw_g(a, t);
    draw_pieces(a, t, 1 - face);
}

void startup_anim_run(void (*home)(int64_t t))
{
    if (!gfx_round() || !store_get("start_anim", 1)) {
        return;
    }
    anim_t *a = anim_make();
    if (!a) {
        ESP_LOGW(TAG, "no memory");
        return;
    }
    const int64_t t0 = esp_timer_get_time();
    int frames = 0;
    led_ring_startup(true);
    for (;;) {
        const float t = (float)(esp_timer_get_time() - t0) / 1e6f;
        input_event_t ev;
        bool touch = false;
        while (input_get(&ev)) {
            touch = true;
        }
        if (touch || t >= T_END) {
            break;
        }
        frame(a, t, home);
        board_lcd_flush(gfx_swap(), gfx_orient() | gfx_frame_bits());  // (it waits until the frame before is out)
        if (!frames++) {
            board_backlight(g_settings.brightness);
        }
    }
    const int ms = (int)((esp_timer_get_time() - t0) / 1000);
    ESP_LOGI(TAG, "%d frames in %d ms", frames, ms);
    home(esp_timer_get_time() / 1000);  // (the home screen with nothing over it: its next own frame can be a second away)
    board_lcd_flush(gfx_swap(), gfx_orient() | gfx_frame_bits());
    if (ms < (int)(T_END * 1000)) {
        led_ring_startup(false);
        input_flush();
    }
    heap_caps_free(a);
}

#endif  // CONFIG_TFN_STARTUP_ANIM
