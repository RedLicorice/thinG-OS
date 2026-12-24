// THE START ANIMATION (startup_anim.h). A frame is a function of the time only: a slow frame makes the motion less
// smooth, never longer. All positions are pixels of a screen of 466 x 466 from its middle; the drawing functions scale
// them to the frame. The G is a small watch face: 53 ticks, one each 6 degrees, and the 7 free places are its opening.
// Its time stops at T_HOLD, when the word is complete, and goes on when the system is ready. The part before that runs in
// a task of its own (the start of the board goes on), the rest on the app task. Its memory (about 550 KB of PSRAM, 24 KB of internal RAM) lives only while it runs.
// THE SPEED: the frame buffer is in PSRAM, which the flush reads at the same time. So a frame clears only the tiles that
// the last frame in this buffer drew on, the lights and the edges have no square root for each pixel, and the home
// screen is drawn one time, while the word stands still.
#include "startup_anim.h"

#if CONFIG_TFN_STARTUP_ANIM

#include <math.h>
#include <string.h>
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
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
#define T_HOLD  1.40f  // the word is complete: the time stops here until the system is ready
#define T_BANG  1.56f  // the G explodes
#define T_FACE  2.20f  // the home screen fades in
#define T_LAND  2.36f  // each piece is on its tick
#define T_END   2.50f

#define HOLD_MIN 0.7f   // the word stays at least so long
#define HOLD_MAX 6.0f   // and at most until this time after the start (no network, so no time of day)
#define SHINE_AT 1.08f  // the first light runs over the G
#define SHINE    0.42f  // one turn of the light
#define LAP      1.1f   // the time from one turn to the next

#define FLY   0.36f    // the flight of a dot into its letter
#define FILL  0.08f    // the time in which a letter fills
#define INK   19.0f    // a disc of this radius round each dot fills the letter
#define WAVE  1500.0f  // the speed of the wave of the G
#define SPIN  300.0f   // the turn of the pieces round the screen, degrees
#define ORBIT 219.0f   // the radius of their way

#define NEAR   10
#define DOTS   ((int)(sizeof SA_DOTS / sizeof SA_DOTS[0]))
#define TICKS  53
#define PIECES 60
#define G_R    54.18f  // the outer radius of the G
#define G_W    3.53f   // the width of its ticks

#define SPARKS 790
#define DUST   240
#define LUT    128  // the steps of a glow, by the square of the distance
#define LEVELS 16   // the steps of its light
#define FAINT                                                                                                          \
    3  // the edge of a glow with less than 3 / 31 of red is not drawn: nobody sees it, and it is half of the area
#define GLOW  1024  // the steps of the light behind all
#define TILE  16    // the frame in tiles of 16 x 16, 32 bits for a row of tiles
#define TROWS 32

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
    float r_in, r_out, push, start, width;
    pt_t dir, tick;  // the way out of the G, the way to its tick (the length 1)
    bool gold, hour;
} piece_t;
typedef struct {
    float t, land, c, s;  // a time, how far the pieces are on their ticks, the turn of all of them
} moment_t;
typedef uint32_t lut_t[3][LEVELS][LUT + 1];
typedef struct {
    float scale, cx, cy;  // the frame: px = cx + x * scale
    float shine;          // the light on the G: 0..1 = its way round, else none
    uint32_t seed;
    burst_t dot[DOTS], tick[TICKS];
    piece_t piece[PIECES];
    spark_t spark[SPARKS];
    dust_t dust[DUST];
    lut_t *glow;               // white, gold, light gold; spread colours (px_add)
    uint8_t last[3][LEVELS];   // the first step that is too weak to see
    uint32_t dirty[2][TROWS];  // the tiles with a picture, for each of the two frame buffers
    uint16_t *first;           // the frame buffer of dirty[0]
    uint16_t *home;            // the copy of the home screen
    uint32_t lit[TROWS];       // its tiles that are not black
    uint16_t back[GLOW];
    int mx, my, mw, mh;  // the mask of "thin" in the frame
    uint8_t *near;       // for each pixel of the mask: the way to the nearest dot of its letter, x NEAR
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
// A colour in 32 bits with free bits over each part: green in the high half, red and blue in the low half.
#define SPREAD 0x07E0F81Fu
static inline uint32_t spread(uint16_t be)
{
    const uint32_t d = __builtin_bswap16(be);
    return (d | d << 16) & SPREAD;
}
static inline uint16_t pack(uint32_t v)
{
    return __builtin_bswap16((uint16_t)(v | v >> 16));
}
static inline uint32_t spread_col(col_t c)
{
    return spread(rgb(c.r, c.g, c.b));
}
static inline void px_mix(uint16_t *p, uint32_t c, int k)  // k = 0..32
{
    const uint32_t d = spread(*p);
    *p = pack((d + ((c - d) * (uint32_t)k >> 5)) & SPREAD);
}
static inline void px_add(uint16_t *p, uint32_t c)
{
    uint32_t v = spread(*p) + c;
    const uint32_t rb = v & 0x00010020u, g = v & 0x08000000u;  // (the bits over a full part)
    v |= (rb - (rb >> 5)) | (g - (g >> 6));
    *p = pack(v & SPREAD);
}

// ---------------------------------------------------------------- the tiles
static inline uint32_t bits(int from, int to)  // the bits from..to
{
    return (0xFFFFFFFFu >> (31 - to)) & (0xFFFFFFFFu << from);
}
static inline uint32_t *dirty_now(anim_t *a)
{
    return a->dirty[g_fb != a->first];
}
// a picture comes into this box
static inline void touch(anim_t *a, int xa, int ya, int xb, int yb)
{
    if (xa > xb || ya > yb) {
        return;
    }
    const uint32_t m = bits(xa / TILE, xb / TILE);
    for (int y = ya / TILE; y <= yb / TILE; y++) {
        dirty_now(a)[y] |= m;
    }
}
// calls fn for each run of tiles in the mask of a row
static void each_run(anim_t *a, uint32_t m, int ty, void (*fn)(anim_t *a, int x, int w, int y, int k), int k)
{
    while (m) {
        const int from = __builtin_ctz(m);
        const uint32_t rest = ~(m >> from);
        const int n = rest ? __builtin_ctz(rest) : 32, x = from * TILE, w = imin(gfx_w - x, n * TILE);
        for (int y = ty * TILE; y < imin(gfx_h, (ty + 1) * TILE); y++) {
            fn(a, x, w, y, k);
        }
        m &= n + from >= 32 ? 0 : ~bits(from, from + n - 1);
    }
}
static void clear_run(anim_t *a, int x, int w, int y, int k)
{
    (void)a;
    (void)k;
    memset(row_of(y) + x, 0, (size_t)w * sizeof(uint16_t));
}
static void clear_frame(anim_t *a)
{
    uint32_t *d = dirty_now(a);
    for (int ty = 0; ty * TILE < gfx_h; ty++) {
        each_run(a, d[ty], ty, clear_run, 0);
        d[ty] = 0;
    }
}

// ---------------------------------------------------------------- shapes
// a thick line with round ends and a smooth edge; a point is a disc
static void line(anim_t *a, pt_t p, pt_t q, float width, col_t colour, float alpha)
{
    const float x0 = a->cx + p.x * a->scale, y0 = a->cy + p.y * a->scale, dx = (q.x - p.x) * a->scale,
                dy = (q.y - p.y) * a->scale, r = width * a->scale / 2, len2 = dx * dx + dy * dy, far = r + 0.5f,
                inv = len2 > 0.01f ? 1 / len2 : 0, far2 = far * far, in2 = r > 0.5f ? (r - 0.5f) * (r - 0.5f) : 0,
                k = alpha * 32, gain = k / (far2 - in2);
    if (r <= 0 || k < 1) {
        return;
    }
    const uint32_t c = spread_col(colour);
    const int xa = imax(0, (int)floorf(fminf(x0, x0 + dx) - far)),
              xb = imin(gfx_w - 1, (int)(fmaxf(x0, x0 + dx) + far)),
              ya = imax(0, (int)floorf(fminf(y0, y0 + dy) - far)),
              yb = imin(gfx_h - 1, (int)(fmaxf(y0, y0 + dy) + far));
    touch(a, xa, ya, xb, yb);
    // (a row of a steep line: only the part near the line)
    const bool steep = inv > 0 && fabsf(dy) > 0.5f;
    const float lean = steep ? dx / dy : 0, half = steep ? far * sqrtf(1 + lean * lean) : 0;
    for (int y = ya; y <= yb; y++) {
        uint16_t *row = row_of(y);
        const float py = (float)y + 0.5f - y0, mid = x0 + py * lean;
        const int from = steep ? imax(xa, (int)(mid - half)) : xa, to = steep ? imin(xb, (int)(mid + half)) : xb;
        for (int x = from; x <= to; x++) {
            const float px = (float)x + 0.5f - x0, u = clamp01((px * dx + py * dy) * inv), ex = px - u * dx,
                        ey = py - u * dy, d2 = ex * ex + ey * ey;
            if (d2 < far2) {
                px_mix(row + x, c, (int)(d2 <= in2 ? k : (far2 - d2) * gain));
            }
        }
    }
}
static void disc(anim_t *a, float x, float y, float r, col_t c)
{
    line(a, (pt_t){x, y}, (pt_t){x, y}, 2 * r, c, 1);
}

// a small light: it adds to the picture. size = its diameter
static void glow(anim_t *a, float x, float y, float size, int colour, float alpha)
{
    const float r = size * a->scale / 2, x0 = a->cx + x * a->scale, y0 = a->cy + y * a->scale;
    const int level = (int)(clamp01(alpha) * (LEVELS - 1) + 0.5f), last = a->last[colour][level];
    if (r < 0.5f || !last) {
        return;
    }
    const uint32_t *lut = (*a->glow)[colour][level];
    const float step = (float)LUT / (r * r), far2 = (float)last / step, far = sqrtf(far2);
    if (x0 + far < 0 || y0 + far < 0 || x0 - far >= (float)gfx_w || y0 - far >= (float)gfx_h) {
        return;
    }
    const int ya = imax(0, (int)(y0 - far)), yb = imin(gfx_h - 1, (int)(y0 + far));
    touch(a, imax(0, (int)(x0 - far)), ya, imin(gfx_w - 1, (int)(x0 + far)), yb);
    for (int py = ya; py <= yb; py++) {
        const float dy = (float)py + 0.5f - y0, half2 = far2 - dy * dy;
        if (half2 <= 0) {
            continue;
        }
        const float half = sqrtf(half2), dy2 = dy * dy;
        uint16_t *row = row_of(py);
        const int xb = imin(gfx_w - 1, (int)(x0 + half));
        for (int px = imax(0, (int)(x0 - half)); px <= xb; px++) {
            const float dx = (float)px + 0.5f - x0;
            const int i = (int)((dx * dx + dy2) * step);
            if (i < last) {
                px_add(row + px, lut[i]);
            }
        }
    }
}

// one part of a ring in one row
static void ring_span(anim_t *a, int y, int from, int to, float x0, float dy2, float r, float half, float k)
{
    from = imax(0, from);
    to = imin(gfx_w - 1, to);
    touch(a, from, y, to, y);
    uint16_t *row = row_of(y);
    for (int x = from; x <= to; x++) {
        const float dx = (float)x + 0.5f - x0, d = fabsf(sqrtf(dx * dx + dy2) - r);
        if (d < half + 0.5f) {
            px_add(row + x, spread_col(col_mix((col_t){0, 0, 0}, GOLD_HI, k * clamp01(half + 0.5f - d))));
        }
    }
}
// a thin circle of light round (x, 0)
static void ring(anim_t *a, float x, float radius, float width, float alpha)
{
    const float r = radius * a->scale, half = width * a->scale / 2, x0 = a->cx + x * a->scale, out = r + half + 1,
                in = r - half - 1;
    for (int y = 0; y < gfx_h; y++) {
        const float dy = (float)y + 0.5f - a->cy, dy2 = dy * dy;
        if (dy2 >= out * out) {
            continue;
        }
        const float xo = sqrtf(out * out - dy2), xi = in > 0 && dy2 < in * in ? sqrtf(in * in - dy2) : 0;
        ring_span(a, y, (int)(x0 - xo), (int)(x0 - xi), x0, dy2, r, half, alpha);
        ring_span(a, y, (int)(x0 + xi) + (xi <= 0), (int)(x0 + xo), x0, dy2, r, half, alpha);
    }
}

// ---------------------------------------------------------------- the start: the tables and the particles
// the colour of a glow at u = 0..1 from its middle
static col_t glow_at(col_t c, float u)
{
    const float k = u < 0.16f  ? mix(1, 0.95f, u / 0.16f)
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

// the way from each pixel of a letter to the nearest dot of that letter
static void near_make(anim_t *a)
{
    for (int l = 0; l < 4; l++) {
        const int x0 = l ? (int)(SA_THIN_END[l - 1] * a->scale) : 0,
                  x1 = imin(a->mw, (int)(SA_THIN_END[l] * a->scale) + 2);
        for (int y = 0; y < a->mh; y++) {
            for (int x = x0; x < x1; x++) {
                if (!a->mask[y * a->mw + x]) {
                    continue;
                }
                const float px = ((float)(a->mx + x) + 0.5f - a->cx) / a->scale,
                            py = ((float)(a->my + y) + 0.5f - a->cy) / a->scale;
                float near2 = 600;
                for (int i = 0; i < DOTS; i++) {
                    const float dx = SA_DOTS[i].x - px, dy = SA_DOTS[i].y - py;
                    near2 = SA_DOTS[i].letter == l ? fminf(near2, dx * dx + dy * dy) : near2;
                }
                a->near[y * a->mw + x] = (uint8_t)(sqrtf(near2) * NEAR);
            }
        }
    }
}
static void glow_make(anim_t *a)
{
    const col_t c[3] = {WHITE, GOLD, GOLD_HI};
    for (int i = 0; i < 3 * LEVELS * LUT; i++) {
        const int k = i / LUT / LEVELS, level = i / LUT % LEVELS, step = i % LUT;
        const col_t v = glow_at(c[k], sqrtf(((float)step + 0.5f) / LUT));
        (*a->glow)[k][level][step] = spread_col(col_mix((col_t){0, 0, 0}, v, (float)level / (LEVELS - 1)));
        if (((*a->glow)[k][level][step] & 0xF800) >> 11 >= FAINT) {
            a->last[k][level] = (uint8_t)(step + 1);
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
            *p = (piece_t){.dir = polar(1, tick_angle(i)),
                           .r_in = tick_in(i),
                           .r_out = G_R - G_W / 2,
                           .start = T_BANG,
                           .width = G_W,
                           .gold = true};
        } else {
            const float x = SA_DOTS[FROM[i - TICKS]].x - SA_G_X, y = SA_DOTS[FROM[i - TICKS]].y, r = hypotf(x, y);
            *p = (piece_t){.dir = {x / r, y / r}, .r_in = r, .r_out = r, .start = T_BANG + r / WAVE, .width = 10.3f};
        }
        const float angle = i < TICKS ? tick_angle(i) : -42.0f + 6.0f * (float)(i - TICKS);
        p->tick = polar(1, angle);
        p->push = 70 + 110 * rnd(a);
        p->hour = (int)angle % 30 == 0;
    }
}

static void anim_free(anim_t *a)
{
    if (a) {
        heap_caps_free(a->glow);
        heap_caps_free(a->home);
        heap_caps_free(a);
    }
}
static anim_t *anim_make(void)
{
    const float scale = (float)gfx_w / 466.0f;
    const int mx = (int)(SA_THIN_X * scale), my = (int)(SA_THIN_Y * scale),
              mw = (int)ceilf((SA_THIN_X + SA_THIN_W) * scale) + 1 - mx,
              mh = (int)ceilf((SA_THIN_Y + SA_THIN_H) * scale) + 1 - my;
    anim_t *a = heap_caps_calloc(1, sizeof *a + (size_t)(mw * mh) * 2, MALLOC_CAP_SPIRAM);
    if (!a) {
        return NULL;
    }
    a->home = heap_caps_malloc((size_t)(gfx_w * gfx_h) * sizeof(uint16_t), MALLOC_CAP_SPIRAM);
    a->glow = heap_caps_calloc(1, sizeof *a->glow, MALLOC_CAP_INTERNAL);
    if (!a->glow) {  // (little internal RAM: it is only slower)
        a->glow = heap_caps_calloc(1, sizeof *a->glow, MALLOC_CAP_SPIRAM);
    }
    if (!a->home || !a->glow || gfx_w > TILE * TROWS || gfx_h > TILE * TROWS) {
        anim_free(a);
        return NULL;
    }
    a->near = a->mask + mw * mh;
    a->first = g_fb;
    memset(a->dirty, 0xFF, sizeof a->dirty);
    a->scale = scale;
    a->cx = (float)gfx_w / 2;
    a->cy = (float)gfx_h / 2;
    a->seed = 11;
    a->mx = mx;
    a->my = my;
    a->mw = mw;
    a->mh = mh;
    mask_make(a);
    near_make(a);
    glow_make(a);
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
    float x = 0, small, big;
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
    clear_frame(a);
    if (r < 1) {
        return;
    }
    for (int i = 0; i < GLOW; i++) {
        const float d = r * sqrtf(((float)i + 0.5f) / GLOW);
        const col_t s = d < rs ? glow_at(GOLD_HI, d / rs) : (col_t){0, 0, 0},
                    b = d < rb ? glow_at(GOLD, d / rb) : (col_t){0, 0, 0};
        a->back[i] = pack(spread_col(s));
        px_add(&a->back[i], spread_col(col_mix((col_t){0, 0, 0}, b, 0.7f)));
    }
    const int x0 = (int)(a->cx + x * a->scale), y0 = (int)a->cy, r2 = (int)(r * r);
    const uint32_t step = (uint32_t)(GLOW * 65536.0f / (r * r));
    for (int y = 0; y < gfx_h; y++) {
        const int dy2 = (y - y0) * (y - y0);
        if (dy2 >= r2) {
            continue;
        }
        uint16_t *row = row_of(y);
        const int half = (int)sqrtf((float)(r2 - dy2)), xa = imax(0, x0 - half), xb = imin(gfx_w - 1, x0 + half);
        touch(a, xa, y, xb, y);
        for (int px = xa; px <= xb; px++) {
            const uint32_t d2 = (uint32_t)(dy2 + (px - x0) * (px - x0));
            row[px] = a->back[d2 * step >> 16 & (GLOW - 1)];
        }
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

static void draw_lights(anim_t *a, float t)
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
// a letter: its mask inside the discs of the ink, outside of the wave (the wave comes from the right)
static void draw_letter(anim_t *a, int letter, float ink, float wave)
{
    const int x0 = letter ? (int)(SA_THIN_END[letter - 1] * a->scale) : 0,
              x1 = imin(a->mw, (int)(SA_THIN_END[letter] * a->scale) + 2);
    const float gx = a->cx + SA_G_X * a->scale - (float)a->mx, w2 = wave > 0 ? wave * wave * a->scale * a->scale : 0,
                wet = mix(5.17f, INK, ink) * NEAR;
    const uint32_t c = spread_col(WHITE);
    const uint16_t full = pack(c);
    touch(a, a->mx + x0, a->my, a->mx + x1 - 1, a->my + a->mh - 1);
    for (int y = 0; y < a->mh; y++) {
        uint16_t *row = row_of(a->my + y) + a->mx;
        const uint8_t *m = a->mask + y * a->mw, *near = a->near + y * a->mw;
        const float py = (float)(a->my + y) + 0.5f - a->cy;
        const int end = w2 > py * py ? imin(x1, (int)(gx - sqrtf(w2 - py * py))) : x1;
        for (int x = x0; x < end; x++) {
            if (!m[x]) {
                continue;
            }
            const float k = ink < 1 ? clamp01((wet - (float)near[x]) * (1.0f / NEAR) + 0.5f) : 1;
            if (k >= 1 && m[x] >= 252) {
                row[x] = full;
            } else {
                px_mix(row + x, c, (int)(k * (float)((m[x] + 4) >> 3)));
            }
        }
    }
}
static void draw_thin(anim_t *a, float t)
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
static void draw_g(anim_t *a, float t)
{
    if (t < T_BOOM || t >= T_BANG) {
        return;
    }
    const float u = seg(t, T_BANG - 0.12f, 0.12f), tight = u * u * u, size = 1 - 0.13f * tight, shine = a->shine;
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

static moment_t moment(float t)
{
    const float turn = SPIN * (out3(seg(t, T_BANG, T_LAND - T_BANG)) - 1);
    const pt_t p = polar(1, turn);
    return (moment_t){t, smooth(seg(t, T_LAND - 0.2f, 0.2f)), p.x, p.y};
}
// the two ends of a piece: first straight out of the G, then on its way round the screen, then a tick of the face
static void piece_at(const piece_t *p, const moment_t *m, pt_t end[2])
{
    const float age = fmaxf(0, m->t - p->start), away = p->push * (1 - expf(-9 * age)),
                s = smooth(seg(age, 0.03f, 0.46f)), from[2] = {p->r_in + away, p->r_out + away},
                r[2] = {mix(ORBIT, p->hour ? 207.5f : 214.5f, m->land), mix(ORBIT, 222.7f, m->land)};
    const pt_t turn = {p->tick.x * m->c - p->tick.y * m->s, p->tick.x * m->s + p->tick.y * m->c};
    for (int i = 0; i < 2; i++) {
        end[i] = between((pt_t){SA_G_X + p->dir.x * from[i], p->dir.y * from[i]}, (pt_t){turn.x * r[i], turn.y * r[i]},
                         s);
    }
}
static void draw_pieces(anim_t *a, float t, float alpha)
{
    enum {
        TAIL = 4
    };
    if (t < T_BANG) {
        return;
    }
    moment_t m[TAIL + 1];
    for (int k = 0; k <= TAIL; k++) {
        m[k] = moment(fmaxf(T_BANG, t - 0.055f * (float)k / TAIL));
    }
    const float land = m[0].land;
    for (int i = 0; i < PIECES; i++) {
        const piece_t *p = &a->piece[i];
        if (t < p->start) {
            continue;
        }
        const float w = mix(p->width, p->hour ? 3.5f : mix(3.4f, 2, land), smooth(seg(t, p->start, 0.35f)));
        const col_t c = p->gold ? GOLD : WHITE;
        pt_t now[2], old[2];
        piece_at(p, &m[0], now);
        pt_t from = now[0];
        for (int k = 1; k <= TAIL && land < 1 && m[k].t >= p->start; k++) {  // the tail: the places of the last 55 ms
            piece_at(p, &m[k], old);
            line(a, from, old[0], w * (1 - 0.12f * (float)k), c, 0.5f * (1 - (float)k / (TAIL + 1)) * (1 - land));
            from = old[0];
        }
        line(a, now[0], now[1], w, p->gold ? col_mix(GOLD, HOT, 1 - seg(t, p->start, 0.25f)) : c, alpha);
    }
}

// ---------------------------------------------------------------- the home screen
static void home_copy(anim_t *a, void (*home)(int64_t t))
{
    home(esp_timer_get_time() / 1000);
    gfx_clip_reset();
    memcpy(a->home, g_fb, (size_t)(gfx_w * gfx_h) * sizeof(uint16_t));
    for (int y = 0; y < gfx_h; y++) {
        const uint16_t *row = a->home + y * gfx_w;
        for (int x = 0; x < gfx_w; x++) {
            a->lit[y / TILE] |= row[x] ? 1u << (x / TILE) : 0;
        }
    }
    memset(dirty_now(a), 0xFF, sizeof a->dirty[0]);
}
static void fade_run(anim_t *a, int x, int w, int y, int k)
{
    const uint16_t *from = a->home + y * gfx_w + x;
    uint16_t *to = row_of(y) + x;
    for (int i = 0; i < w; i++) {
        to[i] = from[i] ? pack(spread(from[i]) * (uint32_t)k >> 5 & SPREAD) : 0;
    }
}
// the copy of the home screen with k / 32 of its light
static void draw_home(anim_t *a, int k)
{
    clear_frame(a);
    for (int ty = 0; ty * TILE < gfx_h; ty++) {
        each_run(a, a->lit[ty], ty, fade_run, k);
        dirty_now(a)[ty] = a->lit[ty];
    }
}

static void frame(anim_t *a, float t)
{
    const float face = inout2(seg(t, T_FACE, T_END - T_FACE));
    if (face > 0) {
        draw_home(a, (int)(face * 32));
    } else {
        draw_back(a, t);
    }
    draw_lights(a, t);
    draw_thin(a, t);
    draw_g(a, t);
    draw_pieces(a, t, 1 - face);
}

// ---------------------------------------------------------------- the run
static struct {
    anim_t *a;
    int64_t t0;               // the start (us)
    int frames, w;            // the frames so far, the width of the frame
    SemaphoreHandle_t held;   // the word is complete
    SemaphoreHandle_t ended;  // the task draws no more
    volatile bool stop;       // app_main() wants the screen back
} s;

static float real_time(void)
{
    return (float)(esp_timer_get_time() - s.t0) / 1e6f;
}
// one frame at the time t of the animation
static void show(float t)
{
    const float r = real_time() - SHINE_AT;
    s.a->shine = r > 0 ? fmodf(r, LAP) / SHINE : 0;
    frame(s.a, t);
    board_lcd_flush(gfx_swap(), gfx_orient() | gfx_frame_bits());  // (it waits until the frame before is out)
    if (!s.frames++) {
        board_backlight(g_settings.brightness);
    }
}

static void word_task(void *arg)
{
    (void)arg;
    bool held = false;
    while (!s.stop) {
        const float t = real_time();
        if (t >= T_HOLD && !held) {
            held = true;
            xSemaphoreGive(s.held);
        }
        show(fminf(t, T_HOLD));
    }
    xSemaphoreGive(s.ended);
    vTaskDelete(NULL);
}

static void end_all(void)
{
    anim_free(s.a);
    s.a = NULL;
    if (s.held) {
        vSemaphoreDelete(s.held);
    }
    if (s.ended) {
        vSemaphoreDelete(s.ended);
    }
    s.held = s.ended = NULL;
}

void startup_anim_begin(int round)
{
    if (!round || !store_get("start_anim", 1) || store_get("splash_on", 0)) {
        return;
    }
    gfx_set_native(round);
    s.a = gfx_round() ? anim_make() : NULL;
    s.held = xSemaphoreCreateBinary();
    s.ended = xSemaphoreCreateBinary();
    s.w = gfx_w;
    s.t0 = esp_timer_get_time();
    if (!s.a || !s.held || !s.ended || xTaskCreatePinnedToCore(word_task, "start", 4096, NULL, 1, NULL, 1) != pdPASS) {
        ESP_LOGW(TAG, "no animation: no memory");
        end_all();
        return;
    }
    led_ring_startup(LED_START_WORD);
}

void startup_anim_join(void)
{
    if (s.a) {
        xSemaphoreTake(s.held, portMAX_DELAY);
        s.stop = true;
        xSemaphoreTake(s.ended, portMAX_DELAY);
    }
}

void startup_anim_end(void (*home)(int64_t t), bool (*ready)(void))
{
    if (!s.a) {
        return;
    }
    memset(s.a->dirty, 0xFF, sizeof s.a->dirty);  // (the start of the home screen can draw in the frame buffers)
    bool touch = gfx_w != s.w;                    // (the first app has another frame: no explosion)
    float go = 0;                                 // the real time of the end of the hold
    while (!touch) {
        input_event_t ev;
        while (input_get(&ev)) {
            touch = true;
        }
        const float now = real_time();
        const bool is_ready = go > 0 || ready();
        if (go <= 0 && ((is_ready && now >= T_HOLD + HOLD_MIN) || now >= HOLD_MAX)) {
            home_copy(s.a, home);
            go = real_time();
            led_ring_startup(LED_START_BANG);
        }
        const float t = go > 0 ? T_HOLD + real_time() - go : T_HOLD;
        if (t >= T_END) {
            break;
        }
        show(t);
    }
    ESP_LOGI(TAG, "%d frames in %d ms, the word until %d ms", s.frames, (int)(real_time() * 1000), (int)(go * 1000));
    home(esp_timer_get_time() /
         1000);  // (the home screen with nothing over it: its next own frame can be a second away)
    board_lcd_flush(gfx_swap(), gfx_orient() | gfx_frame_bits());
    if (touch) {
        led_ring_startup(LED_START_OFF);
        input_flush();
    }
    end_all();
}

#endif  // CONFIG_TFN_STARTUP_ANIM
