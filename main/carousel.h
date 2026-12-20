#pragma once
// THE ROUND CAROUSEL of a round panel (the Watcher, the AMOLED-1.75C): one item big in the middle, its neighbours on a
// low curve at the sides, its name under it, a row of dots on the lower rim. The menu (menu_round.c) and the
// categories of SETUP (app_settings_cats.c) use it; each one draws the content of its tiles and reads the wheel.
// Touch: a swipe moves the row (a fast release glides on), a tap on the middle item opens it, a tap on a side item
// selects it. The sizes are for a frame of 412 px; CAR_RS() scales them to the frame now (gfx_w).
#include <stdbool.h>
#include <stdint.h>
#include "input.h"

#define CAR_RS(v)   ((v) * gfx_w / 412)
#define CAR_SPAN    CAR_RS(150)  // px between two neighbours (at the middle)
#define CAR_BIG     CAR_RS(150)  // the size of the middle tile
#define CAR_SMALL   CAR_RS(72)   // the size of the tiles at one step and more
#define CAR_CY      CAR_RS(200)  // the centre line of the middle tile
#define CAR_HIST    32           // the last places of the finger in a drag, for its speed at the release
#define CAR_DRAG_PX 10           // finger travel that starts a swipe (the tap limit)

typedef struct {
    float pos;  // the place now (animated), in items
    int sel;    // the selected item
    bool touch, drag, hold_done;
    bool caught;    // this touch stopped a glide: its tap opens nothing
    int x0, press;  // the press: x, and the item under it (-1 = none)
    float pos0;
    int64_t down_t;
    float vel;  // the speed of the glide (items/s; 0 = no glide)
    float h_pos[CAR_HIST];
    int64_t h_t[CAR_HIST];
    int h_n;      // the samples in the ring (all of them; the index = h_n % CAR_HIST)
    int64_t v_t;  // the time of the last sample that moved (ms)
} car_t;

// no touch, no glide; the selection sel (clamped to n items), shown at its place
void car_reset(car_t *c, int sel, int n);
// select item i (clamped to n items); a tick and a tick of the motor when it changes
void car_select(car_t *c, int i, int n);
// a touch event; IN_TAP on the middle item gives the item to open, else -1
int car_input(car_t *c, const input_event_t *ev, int n);
// the glide after a swipe, else the move to the selected item (dt: s)
void car_glide(car_t *c, float dt, int n);
// the size and the place of item i (its top-left corner)
void car_geom(const car_t *c, int i, int *x, int *y, int *s);
int car_item_at(const car_t *c, int x, int y, int n);

// THE LOOK. The sky (ta: the colour of the middle; AMOLED NERO: true black with a thin edge), then the caller draws its
// stars, then the rim.
void car_sky(const uint8_t ta[3]);
void car_rim(const uint8_t ta[3]);
// the tiles near the middle, the far ones first: tile(i, x, y, s, sel, ctx) draws each one between car_tile_glow() and
// car_tile_edge() (the glow and the ring of the selected tile, the round corners, the dark of the others)
void car_tiles(const car_t *c, int n, void (*tile)(int i, int x, int y, int s, bool sel, void *ctx), void *ctx);
void car_tile_glow(int x, int y, int s, bool sel);
void car_tile_edge(int x, int y, int s, bool sel);
// the name of the selected item under the middle tile; returns its baseline
int car_name(const char *name);
// the place in the row: dots on the lower rim (the selected one big); many items: a thin arc and one dot
void car_dots(const car_t *c, int n);
