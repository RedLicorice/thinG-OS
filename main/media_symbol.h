#pragma once
// The symbols of the media keys (the app IPHONE, the drawer): previous, play or pause, next.
#include "ios_proto.h"
#include "../libs/tficon/tficon.h"

// cmd: AMS_CMD_PREV, AMS_CMD_TOGGLE (playing: the pause) or AMS_CMD_NEXT; the centre x, y; u = the scale (1: 40 px)
static inline void media_symbol(int cmd, float x, float y, float u, bool playing, uint16_t c)
{
    if (cmd == AMS_CMD_TOGGLE && playing) {  // two bars
        tfd_rect((int)(x - 15 * u), (int)(y - 17 * u), (int)(10 * u), (int)(34 * u), c, 256);
        tfd_rect((int)(x + 5 * u), (int)(y - 17 * u), (int)(10 * u), (int)(34 * u), c, 256);
    } else if (cmd == AMS_CMD_TOGGLE) {
        const float p[6] = {x - 11 * u, y - 19 * u, x - 11 * u, y + 19 * u, x + 20 * u, y};
        tfd_poly(p, 3, c, 256);
    } else {
        const float d = cmd == AMS_CMD_NEXT ? 1.0f : -1.0f;  // (next: the triangles point right)
        for (int i = 0; i < 2; i++) {
            const float o = (i ? 2 : -14) * u * d;
            const float p[6] = {x + o - 8 * u * d, y - 12 * u, x + o - 8 * u * d, y + 12 * u, x + o + 10 * u * d, y};
            tfd_poly(p, 3, c, 256);
        }
        tfd_rect((int)(x + d * 14 * u - 2 * u), (int)(y - 12 * u), (int)(4 * u) + 1, (int)(24 * u), c, 256);
    }
}
