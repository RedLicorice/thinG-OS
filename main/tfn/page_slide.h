#pragma once
// TWO PAGES SIDE BY SIDE ON THE SCREEN (the watch face and its pages, the drawer, WEATHER): two pictures of the frame,
// one next to the other.
#include <stdint.h>
#include <string.h>
#include "gfx.h"

// The border between the pages is at the column o (0..gfx_w): the end of the picture left, then the start of right.
static inline void page_slide_draw(const uint16_t *left, const uint16_t *right, int o)
{
    const int W = gfx_w;
    o = o < 0 ? 0 : o > W ? W : o;
    for (int y = 0; y < gfx_h; y++) {
        uint16_t *d = &g_fb[y * W];
        memcpy(d, &left[y * W + W - o], (size_t)o * 2);
        memcpy(d + o, &right[y * W], (size_t)(W - o) * 2);
    }
}

// The same for two pages one under the other: the border is at the row o (0..gfx_h).
static inline void page_slide_draw_v(const uint16_t *top, const uint16_t *bottom, int o)
{
    const int W = gfx_w, H = gfx_h;
    o = o < 0 ? 0 : o > H ? H : o;
    memcpy(g_fb, &top[(H - o) * W], (size_t)o * W * 2);
    memcpy(&g_fb[o * W], bottom, (size_t)(H - o) * W * 2);
}

// The page to go to when the finger lifts: off = the way of the pages now, base = at the press, lim = the way of the
// other page (+-gfx_w), vel = px/ms. True: the other page.
static inline bool page_slide_goes(float off, float base, float lim, float vel)
{
    if (vel > 0.45f || vel < -0.45f) {
        return vel * lim > 0;
    }
    const float d = off - base;
    if (d > gfx_w * 0.3f || d < -gfx_w * 0.3f) {  // (a slow move of a third of the screen goes on too)
        return d * lim > 0;
    }
    return (off < 0 ? -off : off) > gfx_w / 2.0f;
}
