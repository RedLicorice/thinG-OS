#pragma once
// THE START ANIMATION (CONFIG_TFN_STARTUP_ANIM; a round panel): the logo of thinG OS while the board starts. A light
// bursts, its dust makes the word "thinG", and the word stays, with a light that turns on the G, until the system is
// ready. Then the G explodes, and its ticks fly to the edge as the ticks of the home screen, which fades in. The ring of
// lights of a knob shows its own part (led_ring_core.h).
// The word is drawn by a task of its own, so that app_main() goes on with the start at the same time. In that time only
// that task draws (g_fb, gfx_swap(), board_lcd_flush()). app_main() calls the three functions in this order, one time.
#include <stdbool.h>
#include <stdint.h>
#include "sdkconfig.h"

#if CONFIG_TFN_STARTUP_ANIM

// Starts the animation in the frame of the home screen (round = its app_t.round). Nothing happens when that frame is
// not round, when the store key "start_anim" is 0, when the manager set a start picture
// (sysui_splash()), or with no memory; then the other two functions do nothing.
void startup_anim_begin(int round);
// Waits until the word is complete and the task has ended: the drawing belongs to the caller again.
void startup_anim_join(void);
// Shows the word until ready() is true (it is called for each frame; 10 s at most), then the explosion and the home
// screen. A touch ends it. home(t) draws the frame of the home screen into g_fb.
void startup_anim_end(void (*home)(int64_t t), bool (*ready)(void));

#else

static inline void startup_anim_begin(int round)
{
    (void)round;
}
static inline void startup_anim_join(void)
{
}
static inline void startup_anim_end(void (*home)(int64_t t), bool (*ready)(void))
{
    (void)home;
    (void)ready;
}

#endif
