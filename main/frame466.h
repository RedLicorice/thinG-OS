#pragma once
// THE 466 FRAME: the layout of a system app in the pixels of the round panel of 466 x 466 (APP_ROUND_HI); on another
// frame it scales into the middle square. The apps IPHONE and CAMERA REMOTE. Call f466_layout() first in render() and in
// input(). One user = one .c file (the scale is static).
#include <math.h>
#include "gfx.h"
#include "uikit.h"
#include "tfn/theme.h"

static float s_k;       // the scale: the frame of 466 px into the frame of this panel
static int s_x0, s_y0;  // the top left of the 466 square

static inline int px(float v)
{
    return (int)lroundf(v * s_k);
}
static inline int X(float v)
{
    return s_x0 + px(v);
}
static inline int Y(float v)
{
    return s_y0 + px(v);
}
static inline void f466_layout(void)
{
    const int side = gfx_w < gfx_h ? gfx_w : gfx_h;
    s_k = side / 466.0f;
    s_x0 = (gfx_w - side) / 2;
    s_y0 = (gfx_h - side) / 2;
}

// a box in the look of the theme: glass on black, or the classic card (kind: THEME_GLASS_*)
static inline void f466_box(int x, int y, int w, int h, int r, int kind)
{
    if (theme_glass()) {
        theme_glass_box(x, y, w, h, r, kind);
        return;
    }
    const uint16_t fill = kind == THEME_GLASS_GOLD    ? theme_role(THEME_R_GOLD)
                          : kind == THEME_GLASS_PRESS ? theme_role(THEME_R_PRESS)
                          : kind == THEME_GLASS_KEY   ? theme_role(THEME_R_CARD_HI)
                                                      : theme_role(THEME_R_CARD);
    ui_rbox(x, y, w, h, r, fill, theme_role(THEME_R_STROKE), kind == THEME_GLASS_CARD ? 1 : 0);
}
